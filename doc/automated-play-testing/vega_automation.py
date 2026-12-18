#!/usr/bin/env python3
"""
Shared utilities for automated Vega Strike play testing on KDE/Wayland.

Provides helpers for window management (kdotool), screenshots (spectacle),
OCR-based button finding (Tesseract/pytesseract), and input simulation (dotool).

Python package dependencies can be installed with:
    pip install -r doc/automated-play-testing/requirements.txt
"""
import re
import subprocess
import time
import os
from collections import namedtuple
from re import Pattern, Match
from typing import SupportsInt, Any

import levenshtein_distance
import pytesseract
from PIL import Image
from PIL.ImageFile import ImageFile

CLEAN_WORD_STRIP_OUT = '.,;:!?()[]{}"\'\'-'

# Maximum Levenshtein distance for OCR fuzzy matching.
# OCR may misread characters (e.g., "Launch" → "Paunch"); a distance of 2
# allows for two character substitutions, insertions, or deletions.
OCR_MAX_EDIT_DISTANCE: int = 2
OCR_SHORT_WORD_THRESHOLD: int = 5

POSITION_RE: Pattern[str] = re.compile(r'^ {2}Position: (\d+)(?:\.\d+)?,(\d+)(?:\.\d+)?$')
GEOMETRY_RE: Pattern[str] = re.compile(r'^ {2}Geometry: (\d+)(?:\.\d+)?x(\d+)(?:\.\d+)?$')
MODE_RE: Pattern[str] = re.compile(r'^[ \t]+mode:\r?\n[ \t]+width: (\d+) px, height: (\d+) px, refresh: \d+(?:\.\d+)? Hz,\r?\n[ \t]+flags: current$')

# Y-coordinate scaling factor for the Main Menu on KDE/Wayland.
# The Main Menu viewport Y positions are systematically biased downward on this
# platform; multiplying the word's top offset by this factor (0.95) shifts the
# computed position upward so clicks land on the intended button.
MAIN_MENU_BUTTON_Y_ADJUSTMENT: float = 0.95


def run_cmd(cmd: str, shell: bool = True) -> tuple[str, int]:
    """Run a shell command and return (stdout, returncode).

    :rtype: tuple[str, int]
    :param cmd: The command to run
    :param shell: Whether to execute the specified command through the shell
    :return: A tuple containing the stdout and return code
    """
    env = os.environ.copy()
    result = subprocess.run(cmd, shell=shell, capture_output=True, text=True, env=env)
    return result.stdout.strip(), result.returncode


def take_screenshot(path: str, active_window_only: bool, verbose: bool = False) -> bool:
    """
    Take a screenshot using spectacle (Wayland-compatible).

    :return: A bool indicating whether the operation was successful
    :rtype: bool
    :param verbose: Print debug info
    :param active_window_only: Take the screenshot of the active window only? (True) Or of the entire screen? (False)
    :param path: Output file path for the screenshot
    """
    if active_window_only:
        command_string = f'spectacle --activewindow --background --nonotify --output {path} 2>/dev/null'
    else:
        command_string = f'spectacle --fullscreen --background --nonotify --output {path} 2>/dev/null'
    out, rc = run_cmd(command_string)
    if rc != 0:
        if verbose:
            print(f"spectacle failed: {out}")
    return rc == 0


def find_window_by_class(klass: str, verbose: bool = False) -> str:
    """
    Find the window ID of the window with the specified class.

    :rtype: str
    :param klass: The window class to look for
    :param verbose: Print debug info
    :return: The window ID. If more than one is found, return the first one
    """
    out, rc = run_cmd(f'kdotool search --class {klass}')
    if rc != 0:
        if verbose:
            print(f"kdotool failed: {out}")
        return ""

    output_lines: list[str] = out.splitlines()
    if len(output_lines) < 1:
        if verbose:
            print("kdotool failed: no output")
    first_output_line: str = output_lines[0]
    return first_output_line.strip()


def find_vega_strike_window(verbose: bool = False) -> str:
    """
    Find the window ID of the Vega Strike window
    :rtype: str
    :param verbose:  Print debug info
    :return: The window ID. If more than one is found, return the first one
    """
    return find_window_by_class('vegastrike-engine', verbose=verbose)


def activate_window(window_id: str, verbose: bool = False) -> bool:
    """
    Activate the window with the specified ID.

    :rtype: bool
    :param window_id: The window ID to activate
    :param verbose: Print debug info
    :return: A bool indicating whether the operation was successful
    """
    out, rc = run_cmd(f'kdotool windowactivate {window_id}')
    if rc != 0:
        if verbose:
            print(f"kdotool failed: {out}")
    return rc == 0


def get_window_geometry(window_id: str, verbose: bool = False) -> tuple[int, int, int, int] | None:
    """
    Get the window geometry of the window with the specified ID.

    :rtype: tuple[int, int, int, int] | None
    :param window_id: The window ID whose geometry to get
    :param verbose: Print debug info
    :return: The window geometry(x, y, width, height) or None on failure
    """
    out, rc = run_cmd(f'kdotool getwindowgeometry {window_id}')
    if rc != 0:
        if verbose:
            print(f"kdotool failed: {out}")
        return None
    output_lines = out.splitlines()
    if len(output_lines) < 3:
        if verbose:
            print("kdotool failed: too few lines")
        return None
    if output_lines[0] != f'Window {window_id}':
        if verbose:
            print(f"kdotool failed: First line of output, '{output_lines[0]}', did not match expected value 'Window {window_id}'")
        return None
    position_match: Match[str] | None = re.fullmatch(POSITION_RE, output_lines[1])
    if position_match is None:
        if verbose:
            print(f"kdotool failed: Second line of output, '{output_lines[1]}', did not match expected pattern, '{POSITION_RE}'")
        return None
    window_x, window_y = position_match.groups()
    geometry_match: Match[str] | None = re.fullmatch(GEOMETRY_RE, output_lines[2])
    if geometry_match is None:
        if verbose:
            print(f"kdotool failed: Third line of output, '{output_lines[2]}', did not match expected pattern, '{GEOMETRY_RE}'")
        return None
    window_width, window_height = geometry_match.groups()
    if verbose:
        print(f"kdotool successfully parsed window '{window_id}'. Window X: {window_x}, Window Y: {window_y}, Window Width: {window_width}, Window Height: {window_height}")
    return int(window_x), int(window_y), int(window_width), int(window_height)


def ocr_text_via_command_line(screenshot_path: str, verbose: bool = False) -> str:
    """Run Tesseract OCR on a screenshot and return the detected text.

    Returns the detected text as a string, or empty string on failure.

    :rtype: str
    :param screenshot_path: The path to the screenshot file to read
    :param verbose: Print debug info
    :return: The detected text as a string, or empty string on failure
    """
    try:
        cmd = f'tesseract {screenshot_path} stdout 2>/dev/null'
        text, rc = run_cmd(cmd)
        if rc == 0 and text:
            if verbose:
                print(f"OCR detected text: {text[:200]}")
            return text
        else:
            if verbose:
                print(f"Warning: OCR failed or returned empty text")
            return ""
    except Exception as e:
        if verbose:
            print(f"Warning: OCR error: {e}")
        return ""


class TextFoundWhere:
    def __init__(self, text: str, left: int, top: int, width: int, height: int) -> None:
        self.text = text
        self.left = left
        self.top = top
        self.width = width
        self.height = height

    def __str__(self) -> str:
        return f"'{self.text}'@({self.left},{self.top})"

    def __repr__(self) -> str:
        cls = self.__class__.__name__
        return f"{cls}(text={self.text}, left={self.left!r}, top={self.top!r}, width={self.width!r}, height={self.height!r})"

    def __eq__(self, other: object) -> bool:
        return self.__class__ == other.__class__ and self.text == other.text and self.left == other.left and self.top == other.top and self.width == other.width and self.height == other.height

    def __hash__(self) -> int:
        return hash((self.text, self.left, self.top, self.width, self.height))


def find_button_via_ocr(screenshot_path: str, button_texts: set[str], window_x: int = 0, window_y: int = 0, window_width: int = 0, window_height: int = 0, crop_x_starting_percent: float | int = 0, crop_y_starting_percent: float | int = 0, crop_x_ending_percent: float | int = 100, crop_y_ending_percent: float | int = 100, main_menu: bool = False, verbose: bool = False) -> tuple[int, int] | None:
    """
    Find a button with any of the specified texts in the specified area of the screenshot and
    return its absolute screen coordinates.  Uses Levenshtein distance (≤{OCR_MAX_EDIT_DISTANCE})
    per target so that OCR misreads (e.g., "Launch" read as "Paunch") still match.

    On Wayland with HiDPI scaling, the screenshot may be at a different resolution than
    the logical window size.  This function calculates the scale factor and uses it to
    convert screenshot-space OCR positions to logical screen coordinates.

    :rtype: tuple[int, int] | None
    :param screenshot_path: The path to the screenshot file to read
    :param button_texts: Set of possible button captions to search for (first match wins)
    :param window_x: The window X coordinate on screen (logical pixels)
    :param window_y: The window Y coordinate on screen (logical pixels)
    :param window_width: The logical window width from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param window_height: The logical window height from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param crop_x_starting_percent: The starting horizontal percentage of the screenshot to crop to
    :param crop_y_starting_percent: The starting vertical percentage of the screenshot to crop to
    :param crop_x_ending_percent: The ending horizontal percentage of the screenshot to crop to
    :param crop_y_ending_percent: The ending vertical percentage of the screenshot to crop to
    :param main_menu: If True, apply the Main Menu button Y-coordinate adjustment
        (compensates for systematic downward bias on KDE/Wayland).
    :param verbose: Print debug info
    :return: The absolute coordinates of the center of the button text (logical screen pixels), or None on failure
    """
    img: ImageFile = Image.open(screenshot_path)
    img_w, img_h = img.size
    if verbose:
        print(f"Screenshot dimensions: {img_w}x{img_h}")
        if window_width > 0 and window_height > 0:
            print(f"Window geometry (logical): {window_width}x{window_height}")

    # Crop to specified percentages of the actual screenshot image
    crop_x_start: int = int(img_w * crop_x_starting_percent / 100)
    crop_y_start: int = int(img_h * crop_y_starting_percent / 100)
    crop_x_ending: int = int(img_w * crop_x_ending_percent / 100)
    crop_y_ending: int = int(img_h * crop_y_ending_percent / 100)

    if verbose:
        print(f"crop_x_start: {crop_x_start}")
        print(f"crop_y_start: {crop_y_start}")
        print(f"crop_x_ending: {crop_x_ending}")
        print(f"crop_y_ending: {crop_y_ending}")
    cropped: Image.Image = img.crop((crop_x_start, crop_y_start, crop_x_ending, crop_y_ending))

    # Convert to grayscale for more reliable OCR detection.
    # Tesseract via pytesseract struggles with RGB images from screenshots,
    # often returning empty strings. Grayscale conversion fixes this.
    cropped = cropped.convert('L')

    # Use Tesseract to find word-level bounding boxes
    data: bytes | str | dict[Any, Any] | Any = pytesseract.image_to_data(cropped, output_type=pytesseract.Output.DICT)

    all_ocr_words: list[TextFoundWhere] = []
    for i, ocr_word in enumerate(data['text']):
        t = ocr_word.strip()
        if t:
            all_ocr_words.append(TextFoundWhere(t, int(data['left'][i]), int(data['top'][i]), int(data['width'][i]), int(data['height'][i])))
    if verbose:
        print(f"OCR words in cropped region: {all_ocr_words}")

    # Build a list of lowercased target texts for iteration
    list_of_strings_to_search_for: list[str] = [t.lower() for t in button_texts]
    set_of_strings_to_search_for: set[str] = set(list_of_strings_to_search_for)

    # Look for any of the specified button texts in the detected words using
    # Levenshtein distance.  OCR may misread characters (e.g., "Launch" → "Paunch"),
    # so we accept any detected word whose edit distance from any target is ≤ the threshold.
    for ocr_word in all_ocr_words:
        matched_target = fuzzy_match_search_in_single(set_of_strings_to_search_for, ocr_word.text, exact_match=False, clean_words=True, step_label=step_label)
        if matched_target is not None:
            word_x: int = ocr_word.left
            word_y: int = ocr_word.top
            word_w: int = ocr_word.width
            word_h: int = ocr_word.height

            # Map crop-relative OCR position to screenshot-space pixel coordinates.
            button_center_x_in_screenshot: int = crop_x_start + word_x + word_w // 2
            if main_menu:
                # The Main Menu viewport Y positions need scaling on KDE/Wayland.
                button_center_y_in_screenshot: int = crop_y_start + int(word_y * MAIN_MENU_BUTTON_Y_ADJUSTMENT) + word_h // 2
            else:
                button_center_y_in_screenshot = crop_y_start + word_y + word_h // 2

            # Convert screenshot-space pixels to logical screen coordinates.
            # The screenshot may include window decorations (title bar, borders).
            # Subtract the decoration offsets to get the client-area-relative position,
            # then divide by the display scale to get logical screen coordinates.
            if window_width > 0 and window_height > 0:
                left_border, top_border = estimate_decoration_offsets(
                    img_w, img_h, window_width, window_height, verbose)
                button_center_x_in_client = button_center_x_in_screenshot - left_border
                button_center_y_in_client = button_center_y_in_screenshot - top_border
                display_scale = get_display_scale(verbose=False)
                if display_scale <= 0:
                    display_scale = 1.0
                screen_x: int = int(window_x + button_center_x_in_client / display_scale)
                screen_y: int = int(window_y + button_center_y_in_client / display_scale)
            else:
                screen_x: int = int(window_x + button_center_x_in_screenshot)
                screen_y: int = int(window_y + button_center_y_in_screenshot)

            if verbose:
                print(f"Found '{text_stripped}' at: ({word_x}, {word_y}), size: {word_w}x{word_h}")
                print(f"Position in screenshot: ({button_center_x_in_screenshot}, {button_center_y_in_screenshot})")
                print(f"Position on screen (logical): ({screen_x}, {screen_y})")

            return screen_x, screen_y

    if verbose:
        print(f"Warning: None of the button texts found in screenshot: {button_texts}")
    return None


def fuzzy_match_search_in_single(strings_to_search_for: set[str], string_to_search_in: str, exact_match: bool = False, clean_words: bool = False, step_label: str = "") -> str | None:
    strings_to_search_for_internal = [t.lower() for t in strings_to_search_for]
    if clean_words:
        strings_to_search_for_internal = [t.strip(CLEAN_WORD_STRIP_OUT) for t in strings_to_search_for_internal]
    string_to_search_in_internal = string_to_search_in.lower()
    if clean_words:
        string_to_search_in_internal = string_to_search_in_internal.strip(CLEAN_WORD_STRIP_OUT)

    for string_to_search_for in strings_to_search_for_internal:
        if exact_match:
            edit_distance_threshold = 0
        elif len(string_to_search_for) < OCR_SHORT_WORD_THRESHOLD:
            edit_distance_threshold = 1
        else:
            edit_distance_threshold = OCR_MAX_EDIT_DISTANCE

        if levenshtein_distance.Levenshtein(string_to_search_for, string_to_search_in_internal).distance() <= edit_distance_threshold:
            if verbose:
                print(f"'{step_label}': '{string_to_search_for}' found in '{string_to_search_in}'")
            return string_to_search_for

    if verbose:
        print(f"'{step_label}': none of [{strings_to_search_for}] found in '{string_to_search_in}'")
    return None


def fuzzy_match_search_for_single(string_to_search_for: str, strings_to_search_in: list[str], exact_match: bool = False, clean_words: bool = False, step_label: str = "") -> str | None:
    string_to_search_for_internal = string_to_search_for.lower()
    if clean_words:
        string_to_search_for_internal = string_to_search_for_internal.strip(CLEAN_WORD_STRIP_OUT)
    strings_to_search_in_internal = [t.lower() for t in strings_to_search_in]
    if clean_words:
        strings_to_search_in_internal = [t.strip(CLEAN_WORD_STRIP_OUT) for t in strings_to_search_in_internal]

    if exact_match:
        edit_distance_threshold = 0
    elif len(string_to_search_for_internal) < OCR_SHORT_WORD_THRESHOLD:
        edit_distance_threshold = 1
    else:
        edit_distance_threshold = OCR_MAX_EDIT_DISTANCE

    for string_to_search_in in strings_to_search_in_internal:
        if levenshtein_distance.Levenshtein(string_to_search_for_internal, string_to_search_in).distance() <= edit_distance_threshold:
            if verbose:
                print(f"'{step_label}': '{string_to_search_for}' found in '{string_to_search_in}'")
            return string_to_search_in

    if verbose:
        print(f"'{step_label}': '{string_to_search_for}' not found in [{strings_to_search_in}]")
    return None


def fuzzy_match_search_multi(strings_to_search_for: set[str], strings_to_search_in: list[str], exact_match: bool = False, clean_words: bool = False, step_label: str = "") -> bool:
    # Split the full input (both strings to search for and strings to search in) into clean words (punctuation stripped).
    strings_to_search_for_internal = [t.lower() for t in strings_to_search_for]
    if clean_words:
        strings_to_search_for_internal = [t.strip(CLEAN_WORD_STRIP_OUT) for t in strings_to_search_for_internal]
    strings_to_search_in_internal = [t.lower() for t in strings_to_search_in]
    if clean_words:
        strings_to_search_in_internal = [t.strip(CLEAN_WORD_STRIP_OUT) for t in strings_to_search_in_internal]
    words_to_search_in: list[str] = []
    for word in strings_to_search_in_internal.split():
        if clean_words:
            word = word.strip(CLEAN_WORD_STRIP_OUT)
        if word:
            words_to_search_in.append(word)
    phrases_to_search_for: list[list[str]] = []
    for string_to_search_for in strings_to_search_for_internal:
        phrase_to_search_for: list[str] = []
        for word in string_to_search_for.split():
            if clean_words:
                word = word.strip(CLEAN_WORD_STRIP_OUT)
            if word:
                phrase_to_search_for.append(word)
        if len(phrase_to_search_for) > 0:
            phrases_to_search_for.append(phrase_to_search_for)

    # For each string to search for, check whether its words appear consecutively in the OCR
    # word list, allowing Levenshtein fuzzy matching per word.
    for phrase_to_search_for in phrases_to_search_for:
        if len(phrase_to_search_for) == 1:
            return fuzzy_match_search_for_single(phrase_to_search_for[0], strings_to_search_in_internal, exact_match, clean_words, step_label) is not None
        else:
            for start in range(len(words_to_search_in) - len(phrase_to_search_for) + 1):
                window = words_to_search_in[start:start + len(phrase_to_search_for)]
                if exact_match:
                    edit_distance_threshold = 0
                elif len(phrase_to_search_for) < OCR_SHORT_WORD_THRESHOLD:
                    edit_distance_threshold = 1
                else:
                    edit_distance_threshold = OCR_MAX_EDIT_DISTANCE

                if all(
                    levenshtein_distance.Levenshtein(tw, ow).distance() <= edit_distance_threshold
                    for tw, ow in zip(phrase_to_search_for, window)
                ):
                    if verbose:
                        print(f"'{step_label}': '{phrase_to_search_for}' found in '{window}'")
                    return True

    if verbose:
        print(f"'{step_label}': None of [{strings_to_search_for}] found in [{strings_to_search_in}]")
    return False


def find_button_via_ocr_single(screenshot_path: str, button_text: str, window_x: int = 0, window_y: int = 0, window_width: int = 0, window_height: int = 0, crop_x_starting_percent: float | int = 0, crop_y_starting_percent: float | int = 0, crop_x_ending_percent: float | int = 100, crop_y_ending_percent: float | int = 100, main_menu: bool = False, verbose: bool = False) -> tuple[int, int] | None:
    """
    Find the button with the specified text in the specified area of the screenshot and return its absolute screen coordinates.
    Thin wrapper around ``find_button_via_ocr``.

    :rtype: tuple[int, int] | None
    :param screenshot_path: The path to the screenshot file to read
    :param button_text: The button text to find
    :param window_x: The window X coordinate on screen (logical pixels)
    :param window_y: The window Y coordinate on screen (logical pixels)
    :param window_width: The logical window width from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param window_height: The logical window height from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param crop_x_starting_percent: The starting horizontal percentage of the screenshot to crop to
    :param crop_y_starting_percent: The starting vertical percentage of the screenshot to crop to
    :param crop_x_ending_percent: The ending horizontal percentage of the screenshot to crop to
    :param crop_y_ending_percent: The ending vertical percentage of the screenshot to crop to
    :param main_menu: If True, apply the Main Menu button Y-coordinate adjustment.
    :param verbose: Print debug info
    :return: The absolute coordinates of the center of the button text (logical screen pixels), or None on failure
    """
    return find_button_via_ocr(
        screenshot_path=screenshot_path,
        button_texts={button_text},
        window_x=window_x,
        window_y=window_y,
        window_width=window_width,
        window_height=window_height,
        crop_x_starting_percent=crop_x_starting_percent,
        crop_y_starting_percent=crop_y_starting_percent,
        crop_x_ending_percent=crop_x_ending_percent,
        crop_y_ending_percent=crop_y_ending_percent,
        main_menu=main_menu,
        verbose=verbose
    )


def find_quit_button_via_ocr(screenshot_path: str, window_x: int = 0, window_y: int = 0,
                              window_width: int = 0, window_height: int = 0,
                              verbose: bool = False) -> tuple[int, int] | None:
    """
    Use OCR on a screenshot of the active window to find the Quit button.

    The main menu buttons are in the lower portion of the game window.
    The Quit button is the lowest button. We crop to the bottom portion
    to avoid matching "Quit" in the game logo at the top.

    :rtype: tuple[int, int] | None
    :param screenshot_path: Path to the screenshot image
    :param window_x: The window's X position on the screen (logical pixels)
    :param window_y: The window's Y position on the screen (logical pixels)
    :param window_width: Logical window width from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param window_height: Logical window height from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param verbose:  Print debug info
    :return: Tuple of (screen_x, screen_y) — center of the Quit button (logical pixels), or None
    """
    # Crop to the bottom 55% (starting at 45% from the top) to focus on the
    # button area and avoid matching "Quit" in the game logo at the top.
    return find_button_via_ocr(
        screenshot_path=screenshot_path,
        button_texts={"Quit"},
        window_x=window_x,
        window_y=window_y,
        window_width=window_width,
        window_height=window_height,
        crop_x_starting_percent=0,
        crop_y_starting_percent=45,
        crop_x_ending_percent=100,
        crop_y_ending_percent=100,
        main_menu=True,
        verbose=verbose
    )


def find_confirmation_button_via_ocr(screenshot_path: str, window_x: int = 0, window_y: int = 0,
                                     window_width: int = 0, window_height: int = 0,
                                     verbose: bool = False) -> tuple[int, int] | None:
    """
    Use OCR on a screenshot to find a confirmation dialog button.

    After clicking Quit, the game may show a confirmation dialog.
    Searches for "Yes", "OK", or similar confirmation text.
    Confirmation dialogs appear near the center of the screen, so we crop
    to the center 60% region to avoid false matches elsewhere.

    :rtype: tuple[int, int] | None
    :param screenshot_path: Path to the screenshot image
    :param window_x: The window's X position on the screen (logical pixels)
    :param window_y: The window's Y position on the screen (logical pixels)
    :param window_width: Logical window width from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param window_height: Logical window height from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param verbose: Print debug info
    :return: Tuple of (screen_x, screen_y) — center of the confirmation button (logical pixels), or None
    """
    # Crop to the center 60% (20% margins on all sides) to focus on the
    # confirmation dialog area and avoid false matches elsewhere.
    # These are semantically different words, so we need the set — Levenshtein
    # distance alone cannot bridge "Yes" vs "Ok" vs "Confirm".
    return find_button_via_ocr(
        screenshot_path=screenshot_path,
        button_texts={"Yes", "Ok", "Confirm"},
        window_x=window_x,
        window_y=window_y,
        window_width=window_width,
        window_height=window_height,
        crop_x_starting_percent=20,
        crop_y_starting_percent=20,
        crop_x_ending_percent=80,
        crop_y_ending_percent=80,
        verbose=verbose
    )


def get_display_scale(verbose: bool = False) -> float:
    """
    Get the fractional display scale factor from the system.

    On KDE Plasma with Wayland, the fractional scale is stored in kwinrc.
    Falls back to 1.0 if the scale cannot be determined.

    :rtype: float
    :param verbose: Print debug info
    :return: The display scale factor (e.g., 1.45 for 145% scaling)
    """
    # Try to read from KDE kwinrc
    kwinrc_path = os.path.expanduser('~/.config/kwinrc')
    try:
        with open(kwinrc_path, 'r') as f:
            for line in f:
                line = line.strip()
                if line.startswith('Scale='):
                    scale = float(line.split('=', 1)[1])
                    if verbose:
                        print(f"Display scale from kwinrc: {scale}")
                    return scale
    except (FileNotFoundError, ValueError):
        pass

    # Try GDK_SCALE environment variable
    gdk_scale = os.environ.get('GDK_SCALE')
    if gdk_scale:
        try:
            scale = float(gdk_scale)
            if verbose:
                print(f"Display scale from GDK_SCALE: {scale}")
            return scale
        except ValueError:
            pass

    # Try QT_SCALE_FACTOR environment variable
    qt_scale = os.environ.get('QT_SCALE_FACTOR')
    if qt_scale:
        try:
            scale = float(qt_scale)
            if verbose:
                print(f"Display scale from QT_SCALE_FACTOR: {scale}")
            return scale
        except ValueError:
            pass

    if verbose:
        print("Could not determine display scale, using 1.0")
    return 1.0


def get_display_bounds(verbose: bool = False) -> tuple[int, int]:
    """
    Get the total display resolution in native pixels.

    Tools like xdotool and wayland-info report the native pixel resolution,
    not the logical (scaled) resolution.  For example, a 3840x2160 physical
    display reports 3840x2160 even with 1.5x scaling applied.

    :rtype: tuple[int, int]
    :param verbose: Print debug info
    :return: Tuple of (display_width, display_height) in native pixels
    """
    # Try xdotool first (works on X11 fallback)
    out, _ = run_cmd('xdotool getdisplaygeometry 2>/dev/null')
    if out:
        parts = out.split()
        if len(parts) >= 2:
            dw, dh = int(parts[0]), int(parts[1])
            if verbose:
                print(f"Display geometry (native): {dw}x{dh} (found using xdotool)")
            return dw, dh

    out, _ = run_cmd('wayland-info 2>/dev/null | grep -A 10 "interface: \'wl_output\'" | grep "mode:" -A 3')
    if out:
        mode_match = MODE_RE.fullmatch(out)
        if mode_match:
            dw, dh = int(mode_match.group(1)), int(mode_match.group(2))
            if verbose:
                print(f"Display geometry (native): {dw}x{dh} (found using wayland-info)")
            return dw, dh
    if verbose:
        print("No display geometry found; falling back to default geometry")
    return 3840, 2160


def get_display_bounds_logical(screenshot_w: int = 0, screenshot_h: int = 0,
                               window_w: int = 0, window_h: int = 0,
                               verbose: bool = False) -> tuple[int, int]:
    """
    Get the total display resolution in logical (scaled) pixels.

    dotool's mouseto command uses percentages (0.0 to 1.0) that map to logical
    screen coordinates, not native pixel coordinates.  For example, on a 3840x2160
    display with ~1.45x HiDPI scaling, mouseto 1.0 1.0 moves the mouse to logical
    coordinates around (2647, 1489), not (3840, 2160).

    The logical display size is computed by dividing the native display size by the
    fractional display scale, which is read from the system configuration (e.g.,
    KDE's kwinrc).

    :rtype: tuple[int, int]
    :param screenshot_w: Unused (kept for backward compatibility)
    :param screenshot_h: Unused (kept for backward compatibility)
    :param window_w: Unused (kept for backward compatibility)
    :param window_h: Unused (kept for backward compatibility)
    :param verbose: Print debug info
    :return: Tuple of (display_width, display_height) in logical pixels
    """
    native_w, native_h = get_display_bounds(verbose=False)
    display_scale = get_display_scale(verbose=verbose)
    logical_w = int(native_w / display_scale)
    logical_h = int(native_h / display_scale)
    if verbose:
        print(f"Display geometry (logical): {logical_w}x{logical_h} "
              f"(native {native_w}x{native_h} / display scale {display_scale:.3f})")
    return logical_w, logical_h


def estimate_decoration_offsets(screenshot_w: int, screenshot_h: int,
                                 window_w: int, window_h: int,
                                 verbose: bool = False) -> tuple[float, float]:
    """
    Estimate the window decoration offsets in native screenshot pixels.

    On Wayland, ``spectacle --activewindow`` may capture the window including
    decorations (title bar, borders, shadows).  The decoration offsets are
    estimated from the difference between the screenshot size and the expected
    client area size at the display scale.

    :param screenshot_w: Width of the captured screenshot in native pixels
    :param screenshot_h: Height of the captured screenshot in native pixels
    :param window_w: Logical window width from kdotool
    :param window_h: Logical window height from kdotool
    :param verbose: Print debug info
    :return: Tuple of (left_border_native, top_border_native) in screenshot pixels
    """
    display_scale = get_display_scale(verbose=False)
    if display_scale <= 0:
        display_scale = 1.0

    # Expected client area size at the display scale
    expected_client_w = window_w * display_scale
    expected_client_h = window_h * display_scale

    # Extra pixels beyond the expected client area
    extra_w = max(0, screenshot_w - expected_client_w)
    extra_h = max(0, screenshot_h - expected_client_h)

    # Assume symmetric left/right borders
    left_border = extra_w / 2
    # The title bar is at the top; the rest of the extra height is shadow at the bottom.
    # KDE Plasma default title bar is about 30 logical pixels.
    title_bar_logical = 30.0
    top_border = title_bar_logical * display_scale

    if verbose:
        print(f"Decoration offsets: left={left_border:.1f}px, top={top_border:.1f}px "
              f"(screenshot {screenshot_w}x{screenshot_h}, "
              f"expected client {expected_client_w:.0f}x{expected_client_h:.0f})")
    return left_border, top_border


def estimate_title_bar_height(screenshot_w: int, screenshot_h: int,
                               window_w: int, window_h: int,
                               verbose: bool = False) -> float:
    """
    Estimate the window title bar height in native screenshot pixels.

    On Wayland, ``spectacle --activewindow`` may capture the window including the
    title bar area.  The title bar height is estimated from the difference between
    the screenshot height and the expected client area height at the display scale.

    :param screenshot_w: Width of the captured screenshot in native pixels
    :param screenshot_h: Height of the captured screenshot in native pixels
    :param window_w: Logical window width from kdotool
    :param window_h: Logical window height from kdotool
    :param verbose: Print debug info
    :return: Estimated title bar height in native screenshot pixels
    """
    _, top_border = estimate_decoration_offsets(
        screenshot_w, screenshot_h, window_w, window_h, verbose)
    return top_border


def calculate_scale_factor(screenshot_w: int, screenshot_h: int,
                           window_w: int, window_h: int,
                           verbose: bool = False) -> tuple[float, float]:
    """
    Calculate the HiDPI scaling factor between a screenshot and the window geometry.

    .. deprecated:: Use :func:`get_display_scale` instead.  This function estimates
        the scale from screenshot/window ratios, which is unreliable (title bar
        inflates Y, decorations affect both).  ``get_display_scale`` reads the
        actual fractional scale from the system config (e.g., KDE's kwinrc).

    On Wayland with HiDPI scaling, spectacle captures at a higher resolution than
    the logical window size reported by kdotool.  For example, a 1920x1080 logical
    window may produce a 2973x1796 screenshot on a 1.5x scaled display.

    The X scale factor is used for both dimensions, since the X dimension is not
    affected by the title bar.  The Y dimension may include the title bar area in
    the screenshot, which would inflate the Y scale factor if computed independently.

    :param screenshot_w: Width of the captured screenshot in pixels
    :param screenshot_h: Height of the captured screenshot in pixels
    :param window_w: Logical window width from kdotool
    :param window_h: Logical window height from kdotool
    :param verbose: Print debug info
    :return: Tuple of (scale_x, scale_y) — both set to the X-derived scale
    """
    scale_x = screenshot_w / window_w if window_w > 0 else 1.0
    # Use the X scale for both dimensions to avoid title bar inflation on Y.
    scale_y = scale_x
    if verbose:
        print(f"HiDPI scale factor: {scale_x:.3f}x{scale_y:.3f} "
              f"(screenshot {screenshot_w}x{screenshot_h}, window {window_w}x{window_h})")
    return scale_x, scale_y


def move_mouse_to_position(screen_x: SupportsInt, screen_y: SupportsInt, screen_width: SupportsInt, screen_height: SupportsInt,
                           verbose: bool = False) -> None:
    """
    Move the mouse to the specified screen position using dotool (without clicking).

    dotool uses the Linux uinput device to simulate input events at the
    kernel level, bypassing Wayland's restrictions on cross-process input.
    dotool mouseto uses screen percentages (0.0 to 1.0).

    :param screen_x: Target position X coordinate in screen pixel coordinates
    :param screen_y: Target position Y coordinate in screen pixel coordinates
    :param screen_width: The width of the screen in pixels
    :param screen_height: The height of the screen in pixels
    :param verbose: Print debug info
    """
    screen_x_fraction = screen_x / screen_width
    screen_y_fraction = screen_y / screen_height

    if verbose:
        print(f"Moving mouse to screen percentage ({screen_x_fraction}, {screen_y_fraction})...")

    out, rc = run_cmd(
        f'echo "mouseto {screen_x_fraction} {screen_y_fraction}" | dotool 2>/dev/null')
    if rc != 0 and verbose:
        print(f"dotool mousemove failed: {out}")
    time.sleep(0.3)


def click_at_position(screen_x: SupportsInt, screen_y: SupportsInt, screen_width: SupportsInt, screen_height: SupportsInt,
                      verbose: bool = False) -> None:
    """
    Click at the specified screen position using dotool.

    dotool uses the Linux uinput device to simulate input events at the
    kernel level, bypassing Wayland's restrictions on cross-process input.
    dotool mouseto uses screen pixel coordinates.

    :param screen_x: Target click position X coordinate in screen pixel coordinates
    :param screen_y: Target click position Y coordinate in screen pixel coordinates
    :param screen_width: The width of the screen in pixels
    :param screen_height: The height of the screen in pixels
    :param verbose: Print debug info
    """
    move_mouse_to_position(screen_x, screen_y, screen_width, screen_height, verbose)

    # Click left button
    if verbose:
        print("Clicking...")
    out, rc = run_cmd('echo "click left" | dotool 2>/dev/null')
    if rc != 0 and verbose:
        print(f"dotool click failed: {out}")

    if verbose:
        print("Click sent!")


# === Letterbox calculation ===
# The Main Menu, Intro Monologue, and base/hangar views are letterboxed to an aspect
# ratio derived from their design resolution.  When the window is wider than the
# design aspect, black bars appear on the left and right.  When the window is taller,
# black bars appear on the top and bottom.  Button design coordinates are relative
# to the letterboxed area, not the full window.
# Main Menu: 1280/1024 = 1.25:1
# Intro Monologue: 1024/768 = 1.33:1 (4:3)
# Base/Hangar: varies by config


def calculate_letterbox_region(wx: int, wy: int, ww: int, wh: int,
                                aspect_ratio: float = 1280 / 1024) -> tuple[int, int, int, int]:
    """
    Calculate the letterboxed region within the window.

    The game renders at a fixed aspect ratio derived from the design resolution.
    When the window aspect ratio differs, black bars are added.  This function
    returns the position and size of the actual rendered area within the window,
    fitting the content while maintaining the aspect ratio.

    :param wx: Window X position on screen
    :param wy: Window Y position on screen
    :param ww: Window width in pixels
    :param wh: Window height in pixels
    :param aspect_ratio: The design aspect ratio (width/height). Defaults to 1280/1024 (1.25:1)
        for the Main Menu. Use 1024/768 (1.33:1) for the Intro Monologue screen.
    :return: Tuple of (letterbox_x, letterbox_y, letterbox_w, letterbox_h) in screen coords
    """
    window_aspect = ww / wh

    if window_aspect > aspect_ratio:
        # Window is wider than the design aspect — letterbox horizontally (black bars left/right).
        # The letterbox fills the window height, and width is derived from the aspect.
        lb_h = wh
        lb_w = int(wh * aspect_ratio)
        if lb_w > ww:
            # Defensive: letterbox width exceeds window width, fill width instead.
            lb_w = ww
            lb_h = int(ww / aspect_ratio)
            lb_x = wx
            lb_y = wy + (wh - lb_h) // 2
        else:
            lb_x = wx + (ww - lb_w) // 2
            lb_y = wy
    else:
        # Window is taller (or equal) than the design aspect — letterbox vertically (black bars top/bottom).
        # The letterbox fills the window width, and height is derived from the aspect.
        lb_w = ww
        lb_h = int(ww / aspect_ratio)
        if lb_h > wh:
            # Defensive: letterbox height exceeds window height, fill height instead.
            lb_h = wh
            lb_w = int(wh * aspect_ratio)
            lb_x = wx + (ww - lb_w) // 2
            lb_y = wy
        else:
            lb_x = wx
            lb_y = wy + (wh - lb_h) // 2

    return lb_x, lb_y, lb_w, lb_h


# === Button position calculation helpers ===
# Main menu buttons use design resolution 1280x1024 (from bases/main_menu.py)
# Button text is typically at 60% into the button width (not centered).
MAIN_MENU_DESIGN_W = 1280
MAIN_MENU_DESIGN_H = 1024
MAIN_MENU_TEXT_OFFSET_X = 0.6
MAIN_MENU_ASPECT_RATIO = MAIN_MENU_DESIGN_W / MAIN_MENU_DESIGN_H  # 1.25:1

# Intro monologue buttons use design resolution 1024x768 (from bases/main_menu.py)
# Button text is centered (50% offset).
INTRO_DESIGN_W = 1024
INTRO_DESIGN_H = 768
INTRO_TEXT_OFFSET_X = 0.5
INTRO_ASPECT_RATIO = INTRO_DESIGN_W / INTRO_DESIGN_H  # 1.33:1 (4:3)


def calculate_button_position(wx: int, wy: int, ww: int, wh: int,
                              btn_x: int, btn_y: int, btn_w: int, btn_h: int,
                              text_offset_x: float = MAIN_MENU_TEXT_OFFSET_X,
                              design_w: int = MAIN_MENU_DESIGN_W,
                              design_h: int = MAIN_MENU_DESIGN_H,
                              letterboxed: bool = True,
                              main_menu: bool = False,
                              verbose: bool = False) -> tuple[int, int]:
    """
    Calculate the screen position of a button's text based on design-resolution coordinates.

    Converts design-space button coordinates to actual screen pixel coordinates
    by scaling for the letterboxed region size relative to the design resolution,
    then offsetting to the text position within the button.

    :param wx: Window X position on screen
    :param wy: Window Y position on screen
    :param ww: Window width in pixels
    :param wh: Window height in pixels
    :param btn_x: Button X in design coordinates
    :param btn_y: Button Y in design coordinates
    :param btn_w: Button width in design coordinates
    :param btn_h: Button height in design coordinates
    :param text_offset_x: Horizontal offset fraction (0-1) into button width where text sits
    :param design_w: Design resolution width
    :param design_h: Design resolution height
    :param letterboxed: If True, account for the letterboxed region (default True for menus)
    :param main_menu: If True, apply the Main Menu button Y-coordinate adjustment
        (compensates for systematic downward bias on KDE/Wayland).
    :param verbose: Print debug info
    :return: Tuple of (screen_x, screen_y) — center of the button text
    """
    if letterboxed:
        aspect = design_w / design_h
        lb_x, lb_y, lb_w, lb_h = calculate_letterbox_region(wx, wy, ww, wh, aspect_ratio=aspect)
        if verbose:
            print(f"Letterbox region: ({lb_x}, {lb_y}), size: {lb_w}x{lb_h} (aspect {aspect:.3f})")
        sx = lb_w / design_w
        sy = lb_h / design_h
    else:
        lb_x = wx
        lb_y = wy
        sx = ww / design_w
        sy = wh / design_h

    text_x = btn_x + btn_w * text_offset_x
    if main_menu:
        # The Main Menu viewport Y positions need scaling on KDE/Wayland.
        text_y = int(btn_y * MAIN_MENU_BUTTON_Y_ADJUSTMENT) + btn_h // 2
    else:
        text_y = btn_y + btn_h // 2

    screen_x = int(lb_x + text_x * sx)
    screen_y = int(lb_y + text_y * sy)

    if verbose:
        print(f"Scale: sx={sx:.4f}, sy={sy:.4f}")
        print(f"Design text pos: ({text_x:.1f}, {text_y:.1f})")
        print(f"Screen click pos: ({screen_x}, {screen_y})")

    return screen_x, screen_y


def calculate_main_menu_button_position(wx: int, wy: int, ww: int, wh: int,
                                        btn_x: int, btn_y: int, btn_w: int, btn_h: int,
                                        verbose: bool = False) -> tuple[int, int]:
    """
    Calculate the screen position of a main menu button's text.

    Main menu buttons use design resolution 1280x1024 with text at 60% into button width.
    The main menu is letterboxed to 1.25:1 (1280/1024).

    :return: Tuple of (screen_x, screen_y) — center of the button text
    :param wx: Window X position on screen
    :param wy: Window Y position on screen
    :param ww: Window width in pixels
    :param wh: Window height in pixels
    :param btn_x: Button X in design coordinates
    :param btn_y: Button Y in design coordinates
    :param btn_w: Button width in design coordinates
    :param btn_h: Button height in design coordinates
    :param verbose: Print debug info
    """
    return calculate_button_position(
        wx, wy, ww, wh, btn_x, btn_y, btn_w, btn_h,
        text_offset_x=MAIN_MENU_TEXT_OFFSET_X,
        design_w=MAIN_MENU_DESIGN_W,
        design_h=MAIN_MENU_DESIGN_H,
        letterboxed=True,
        main_menu=True,
        verbose=verbose
    )


def calculate_intro_button_position(wx: int, wy: int, ww: int, wh: int,
                                    btn_x: int, btn_y: int, btn_w: int, btn_h: int,
                                    verbose: bool = False) -> tuple[int, int]:
    """
    Calculate the screen position of an intro monologue button's text.

    Intro monologue uses design resolution 1024x768 with centered text (50% offset).
    The intro monologue is letterboxed to 1.33:1 (4:3).

    :return: Tuple of (screen_x, screen_y) — center of the button text
    :param wx: Window X position on screen
    :param wy: Window Y position on screen
    :param ww: Window width in pixels
    :param wh: Window height in pixels
    :param btn_x: Button X in design coordinates
    :param btn_y: Button Y in design coordinates
    :param btn_w: Button width in design coordinates
    :param btn_h: Button height in design coordinates
    :param verbose: Print debug info
    """
    return calculate_button_position(
        wx, wy, ww, wh, btn_x, btn_y, btn_w, btn_h,
        text_offset_x=INTRO_TEXT_OFFSET_X,
        design_w=INTRO_DESIGN_W,
        design_h=INTRO_DESIGN_H,
        letterboxed=True,
        verbose=verbose
    )


def refresh_window_geometry(window_id: str, verbose: bool = False) -> tuple[int, int, int, int] | None:
    """
    Re-query the window geometry in case the user moved the window.

    :rtype: tuple[int, int, int, int] | None
    :param window_id: The window ID whose geometry to refresh
    :param verbose: Print debug info
    :return: The window geometry (x, y, width, height) or None on failure
    """
    geom = get_window_geometry(window_id, verbose)
    if verbose and geom:
        print(f"Refreshed window geometry: {geom}")
    return geom


def press_key(key: str, verbose: bool = False) -> None:
    """
    Press a key using dotool.

    :param key: The key name to press (e.g. 'escape', 'q')
    :param verbose: Print debug info
    """
    if verbose:
        print(f"Pressing '{key}'...")
    out, rc = run_cmd(f'echo "key {key}" | dotool 2>/dev/null')
    if rc != 0 and verbose:
        print(f"dotool key press failed: {out}")
    time.sleep(0.5)


def verify_screen_single(screenshot_path: str, expected_text: str, step_label: str = "", verbose: bool = False) -> bool:
    """
    Run OCR on a screenshot and verify expected text is visible.
    Thin wrapper around ``verify_screen``.

    :param screenshot_path: Path to the screenshot image file
    :param expected_text: Text phrase to look for in the OCR output
    :param step_label: Human-readable label for log messages
    :param verbose: Print detailed progress
    :return: True if expected text was found, False otherwise
    """
    return verify_screen(screenshot_path, {expected_text}, step_label, verbose)


def verify_screen(screenshot_path: str, expected_text: set[str], step_label: str = "", verbose: bool = False) -> bool:
    """
    Run OCR on a screenshot and verify any of the expected texts are visible.
    Uses Levenshtein distance (≤{OCR_MAX_EDIT_DISTANCE}) per word, so that
    misreads (e.g., "---Intro" read as "--Intro") still match.

    Each target phrase may be one or more words.  For multi-word targets, the
    function checks whether the corresponding OCR words appear consecutively.

    Searches for each string in the set until a match is found.

    :param screenshot_path: Path to the screenshot image file
    :param expected_text: Set of text phrases to look for in the OCR output
    :param step_label: Human-readable label for log messages
    :param verbose: Print detailed progress
    :return: True if any expected text was found, False otherwise
    """
    if verbose:
        print(f"Running OCR to verify {step_label}...")

    text = ocr_text_via_command_line(screenshot_path, verbose=verbose)

    # Split the full OCR output into clean words (punctuation stripped).
    ocr_words: list[str] = []
    for word in text.split():
        clean_word = word.strip(CLEAN_WORD_STRIP_OUT)
        if clean_word:
            ocr_words.append(clean_word.lower())

    # For each target, check whether its words appear consecutively in the OCR
    # word list, allowing Levenshtein fuzzy matching per word.
    if fuzzy_match_search_multi(expected_text, ocr_words, exact_match=False, clean_words=True, step_label=step_label):
        if verbose:
            print(f"Verification succeeded for '{step_label}'")
        return True

    if verbose:
        print(f"Verification failed for '{step_label}': none of {expected_text} found")
    return False


def find_text_in_region_via_ocr(screenshot_path: str,
                                text: str,
                                window_x: int,
                                window_y: int,
                                window_width: int = 0,
                                window_height: int = 0,
                                region_x_percent: float = 0.0,
                                region_y_percent: float = 0.0,
                                region_w_percent: float = 100.0,
                                region_h_percent: float = 100.0,
                                verbose: bool = False) -> tuple[int, int] | None:
    """
    Find text (such as a button label or hotspot caption) in a designated region of a screenshot
    using OCR and return the center screen coordinates.

    General purpose wrapper around ``find_button_via_ocr_single`` for finding any labeled
    clickable region — buttons, hotspots, etc.

    :param screenshot_path: Path to the screenshot image file
    :param text: The text/caption to find
    :param window_x: Window X position on screen (logical pixels)
    :param window_y: Window Y position on screen (logical pixels)
    :param window_width: Logical window width from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param window_height: Logical window height from kdotool (for HiDPI scale calculation).
        If 0, no scaling is applied.
    :param region_x_percent: Starting X of search region as a percentage (0-100)
    :param region_y_percent: Starting Y of search region as a percentage (0-100)
    :param region_w_percent: Width of search region as a percentage (0-100)
    :param region_h_percent: Height of search region as a percentage (0-100)
    :param verbose: Print debug info
    :return: Tuple of (screen_x, screen_y) — center of the found text (logical pixels), or None
    """
    crop_x_end = region_x_percent + region_w_percent
    crop_y_end = region_y_percent + region_h_percent
    return find_button_via_ocr_single(
        screenshot_path=screenshot_path,
        button_text=text,
        window_x=window_x,
        window_y=window_y,
        window_width=window_width,
        window_height=window_height,
        crop_x_starting_percent=region_x_percent,
        crop_y_starting_percent=region_y_percent,
        crop_x_ending_percent=crop_x_end,
        crop_y_ending_percent=crop_y_end,
        verbose=verbose
    )


def find_text_in_letterbox_region_via_ocr(screenshot_path: str,
                                          text: str,
                                          window_x: int,
                                          window_y: int,
                                          window_width: int,
                                          window_height: int,
                                          region_x_percent: float = 0.0,
                                          region_y_percent: float = 0.0,
                                          region_w_percent: float = 100.0,
                                          region_h_percent: float = 100.0,
                                          active_window_only: bool = True,
                                          aspect_ratio: float = 1280 / 1024,
                                          main_menu: bool = False,
                                          verbose: bool = False) -> tuple[int, int] | None:
    """
    Find text in a designated region of the letterboxed area of a screenshot using OCR.

    Unlike ``find_text_in_region_via_ocr``, the region percentages are relative to the
    letterboxed (rendered) area, not the full window.  This function calculates the
    letterbox region first, then maps the relative percentages to screenshot-relative
    crop percentages for the OCR search.

    On Wayland with HiDPI scaling, the screenshot may be at a higher resolution than
    the logical window size.  The letterbox calculation uses the actual screenshot
    dimensions, and the HiDPI scale factor is applied when converting OCR positions
    to logical screen coordinates.

    :param screenshot_path: Path to the screenshot image file
    :param text: The text/caption to find
    :param window_x: Window X position on screen (logical pixels)
    :param window_y: Window Y position on screen (logical pixels)
    :param window_width: Logical window width from kdotool
    :param window_height: Logical window height from kdotool
    :param region_x_percent: Starting X within letterbox as a percentage (0-100)
    :param region_y_percent: Starting Y within letterbox as a percentage (0-100)
    :param region_w_percent: Width of search region within letterbox as a percentage (0-100)
    :param region_h_percent: Height of search region within letterbox as a percentage (0-100)
    :param active_window_only: If True, the screenshot is window-only (no desktop background).
        The letterbox calculation uses the actual screenshot dimensions. Default True.
    :param aspect_ratio: The design aspect ratio (width/height) for the letterbox calculation.
        Defaults to 1280/1024 (1.25:1) for the Main Menu. Use 1024/768 (1.33:1) for Intro Monologue.
    :param main_menu: If True, apply the Main Menu button Y-coordinate adjustment.
    :param verbose: Print debug info
    :return: Tuple of (screen_x, screen_y) — center of the found text (logical pixels), or None
    """
    # Read actual screenshot dimensions — these are what matter for cropping.
    # On Wayland with HiDPI, the screenshot is at native pixel resolution while
    # window_width/window_height are in logical pixels.
    img: ImageFile = Image.open(screenshot_path)
    img_w, img_h = img.size
    img.close()

    if active_window_only:
        # The screenshot may include window decorations.  Use the expected client
        # area size at the display scale for the letterbox calculation, rather than
        # deriving it from the screenshot (which may include title bar, borders,
        # and shadows).
        display_scale = get_display_scale(verbose=False)
        if display_scale <= 0:
            display_scale = 1.0
        client_w = window_width * display_scale
        client_h = window_height * display_scale

        left_border, top_border = estimate_decoration_offsets(
            img_w, img_h, window_width, window_height, verbose)

        # Letterbox within the client area
        lb_x_client, lb_y_client, lb_w, lb_h = calculate_letterbox_region(
            0, 0, int(client_w), int(client_h), aspect_ratio=aspect_ratio)

        # Map client-area letterbox to screenshot space
        lb_rel_x = left_border + lb_x_client
        lb_rel_y = top_border + lb_y_client

        # Convert to screenshot-relative percentages
        crop_x_start = (lb_rel_x + lb_w * region_x_percent / 100) / img_w * 100
        crop_y_start = (lb_rel_y + lb_h * region_y_percent / 100) / img_h * 100
        crop_x_end = (lb_rel_x + lb_w * (region_x_percent + region_w_percent) / 100) / img_w * 100
        crop_y_end = (lb_rel_y + lb_h * (region_y_percent + region_h_percent) / 100) / img_h * 100

        if verbose:
            print(f"Screenshot dimensions: {img_w}x{img_h}")
            print(f"Window geometry (logical): {window_width}x{window_height}")
            print(f"Client area (estimated): {client_w:.0f}x{client_h:.0f}")
            print(f"Letterbox in client area: ({lb_x_client:.0f}, {lb_y_client:.0f}), size {lb_w}x{lb_h}")
            print(f"Letterbox in screenshot: ({lb_rel_x:.0f}, {lb_rel_y:.0f}), size {lb_w}x{lb_h}")
            print(f"Letterbox-relative region: ({region_x_percent}%, {region_y_percent}%), size {region_w_percent}%x{region_h_percent}%")
            print(f"Screenshot-relative crop: ({crop_x_start:.1f}%, {crop_y_start:.1f}%) to ({crop_x_end:.1f}%, {crop_y_end:.1f}%)")

        # Pass the logical window dimensions so find_button_via_ocr_single can
        # calculate the HiDPI scale factor and convert screenshot-space OCR
        # positions to logical screen coordinates.
        return find_button_via_ocr_single(
            screenshot_path=screenshot_path,
            button_text=text,
            window_x=window_x,
            window_y=window_y,
            window_width=window_width,
            window_height=window_height,
            crop_x_starting_percent=crop_x_start,
            crop_y_starting_percent=crop_y_start,
            crop_x_ending_percent=crop_x_end,
            crop_y_ending_percent=crop_y_end,
            main_menu=main_menu,
            verbose=verbose
        )
    else:
        # Full-screen screenshot: use window geometry for letterbox calculation.
        lb_x, lb_y, lb_w, lb_h = calculate_letterbox_region(
            window_x, window_y, window_width, window_height, aspect_ratio=aspect_ratio)
        lb_rel_x = lb_x - window_x
        lb_rel_y = lb_y - window_y
        crop_x_start = (lb_rel_x + lb_w * region_x_percent / 100) / window_width * 100
        crop_y_start = (lb_rel_y + lb_h * region_y_percent / 100) / window_height * 100
        crop_x_end = (lb_rel_x + lb_w * (region_x_percent + region_w_percent) / 100) / window_width * 100
        crop_y_end = (lb_rel_y + lb_h * (region_y_percent + region_h_percent) / 100) / window_height * 100

        return find_button_via_ocr_single(
            screenshot_path=screenshot_path,
            button_text=text,
            window_x=window_x,
            window_y=window_y,
            window_width=window_width,
            window_height=window_height,
            crop_x_starting_percent=crop_x_start,
            crop_y_starting_percent=crop_y_start,
            crop_x_ending_percent=crop_x_end,
            crop_y_ending_percent=crop_y_end,
            verbose=verbose
        )


# === Hotspot pixel-based detection ===
# Hotspots in the hangar/base view are marked by bright blue dots on the screen.
# When hovering, the cursor turns orange and the hotspot name appears in orange
# near the bottom-left of the screen. OCR alone often misses small hotspot labels,
# so we search for the blue indicator first, then verify the caption via OCR.

# === Hotspot geometry per base type ===
# Different base types (ocean, desert, space station, etc.) display their clickable
# hotspots at different positions on the screen.  The geometry is stored as
# percentages of the letterboxed base area (aspect ratio varies by config):
#   (horizontal_min%, horizontal_max%, vertical_min%, vertical_max%)
# The center of that rectangle guides the pixel search to the correct blue cluster.


HotspotGeometry = namedtuple('HotspotGeometry', ['h_min', 'h_max', 'v_min', 'v_max'])


def _hotspot_center(geometry: HotspotGeometry) -> tuple[float, float]:
    """
    Calculate the center of a hotspot geometry as percentages.

    :param geometry: HotspotGeometry namedtuple
    :return: Tuple of (center_x_percent, center_y_percent)
    """
    cx = (geometry.h_min + geometry.h_max) / 2
    cy = (geometry.v_min + geometry.v_max) / 2
    return (cx, cy)


# Known hotspot geometries, keyed by (base_type, hotspot_name).
# Base types follow the naming used in the game's base definition files.
# Hotspot names are the caption text shown when hovering (e.g. "Launch").
HOTSPOT_GEOMETRY: dict[tuple[str, str], HotspotGeometry] = {
    # Ocean-type bases (e.g. Atlantis) — the starting base.
    # Design geometry relative to the letterboxed base area.
    ("ocean", "Launch"): HotspotGeometry(
        h_min=19.53125, h_max=85.64455,
        v_min=24.8698, v_max=82.8125
    ),
}


def get_hotspot_hint_position(
    base_type: str,
    hotspot_name: str,
    window_width: int,
    window_height: int,
    aspect_ratio: float = 1280 / 1024,
) -> tuple[float, float] | None:
    """
    Calculate the hint position for a hotspot on a given base type.

    Looks up the design geometry for the (base_type, hotspot_name) pair and
    returns the center as window coordinates.  The hotspot geometry percentages
    are relative to the letterboxed rendering area, so the letterbox
    region is calculated first.

    Returns None if the combination is not known.

    :param base_type: Base type string (e.g. "ocean", "desert", "space_station")
    :param hotspot_name: Hotspot caption text (e.g. "Launch")
    :param window_width: Current window width in pixels
    :param window_height: Current window height in pixels
    :param aspect_ratio: The design aspect ratio (width/height) for the letterbox
        calculation. Defaults to 1280/1024 (1.25:1).
    :return: Tuple of (hint_x, hint_y) in window coordinates, or None
    """
    geometry = HOTSPOT_GEOMETRY.get((base_type, hotspot_name))
    if geometry is None:
        return None
    cx_pct, cy_pct = _hotspot_center(geometry)
    # Hotspot geometry is relative to the letterboxed area, not the full window.
    lb_x, lb_y, lb_w, lb_h = calculate_letterbox_region(
        0, 0, window_width, window_height, aspect_ratio=aspect_ratio)
    return (lb_x + lb_w * cx_pct / 100, lb_y + lb_h * cy_pct / 100)


def _is_bright_blue_pixel(r: int, g: int, b: int, blue_threshold: int = 80) -> bool:
    """
    Check whether a pixel is a blue-dominant color (hotspot indicator ring).

    Hotspot markers are blue-purple starburst shapes with a bright center.
    The blue channel dominates the color, but red and green may be present
    in the purple-tinged outer ring.  This test catches the full range of
    blue-to-purple tones in the starburst glow.

    :param r: Red channel value (0-255)
    :param g: Green channel value (0-255)
    :param b: Blue channel value (0-255)
    :param blue_threshold: Minimum blue channel value for a hotspot pixel
    :return: True if the pixel is blue-dominant
    """
    return b > r and b > g and b >= blue_threshold


def _is_hotspot_ring_pixel(r: int, g: int, b: int) -> bool:
    """
    Check whether a pixel belongs to the blue/purple ring surrounding a hotspot center.

    The ring is blue-purple: blue dominates, and red may be present (purple tint),
    but green is suppressed relative to blue.  The pixel must not be so bright
    that it looks like the center itself.

    :param r: Red channel value (0-255)
    :param g: Green channel value (0-255)
    :param b: Blue channel value (0-255)
    :return: True if the pixel looks like a blue/purple ring pixel
    """
    # Blue must dominate and be significant.
    if b <= 60:
        return False
    # Blue > green ensures blue/purple rather than white/gray/green.
    if b <= g:
        return False
    # The pixel should not be a bright center pixel (all channels high and similar).
    # If all three channels are high and close together, it's the center, not the ring.
    brightness = (r + g + b) / 3
    if brightness >= 180 and abs(r - g) <= 30 and abs(g - b) <= 30 and abs(r - b) <= 30:
        return False
    return True


def _is_hotspot_center_pixel(r: int, g: int, b: int, brightness_threshold: int = 180) -> bool:
    """
    Check whether a pixel is a bright hotspot center (white/gray).

    The center of the hotspot marker is a small white/gray circle surrounded
    by the blue-purple ring.  All three channels are high and close together
    (neutral gray/white, not colored).

    :param r: Red channel value (0-255)
    :param g: Green channel value (0-255)
    :param b: Blue channel value (0-255)
    :param brightness_threshold: Minimum value for each channel (raised to 180
        to require a truly bright center, matching the reference screenshots)
    :return: True if the pixel is a bright neutral center pixel
    """
    if r < brightness_threshold or g < brightness_threshold or b < brightness_threshold:
        return False
    # The center must be neutral (gray/white), not strongly colored.
    # Channels should be within 40 of each other to rule out colored bright pixels.
    if abs(r - g) > 40 or abs(g - b) > 40 or abs(r - b) > 40:
        return False
    return True


def _cluster_blue_pixels(pixels_list: list[tuple[int, int]], cluster_distance: int = 30) -> list[list[tuple[int, int]]]:
    """
    Group blue pixels into clusters based on proximity.

    Pixels within `cluster_distance` of each other belong to the same cluster.
    Uses a simple single-pass greedy clustering algorithm.

    :param pixels_list: List of (x, y) tuples of blue pixels
    :param cluster_distance: Maximum distance between pixels to be in the same cluster
    :return: List of clusters, each cluster is a list of (x, y) tuples
    """
    if not pixels_list:
        return []

    clusters: list[list[tuple[int, int]]] = []
    cluster_centers: list[tuple[float, float]] = []
    dist_sq = cluster_distance * cluster_distance

    for px, py in pixels_list:
        best_cluster = -1
        best_dist_sq = dist_sq

        for i, (cx, cy) in enumerate(cluster_centers):
            d_sq = (px - cx) ** 2 + (py - cy) ** 2
            if d_sq < best_dist_sq:
                best_dist_sq = d_sq
                best_cluster = i

        if best_cluster >= 0:
            clusters[best_cluster].append((px, py))
            # Update cluster center incrementally
            cluster = clusters[best_cluster]
            n = len(cluster)
            new_cx = (cluster_centers[best_cluster][0] * (n - 1) + px) / n
            new_cy = (cluster_centers[best_cluster][1] * (n - 1) + py) / n
            cluster_centers[best_cluster] = (new_cx, new_cy)
        else:
            clusters.append([(px, py)])
            cluster_centers.append((float(px), float(py)))

    return clusters


def _cluster_center(cluster: list[tuple[int, int]]) -> tuple[float, float]:
    """
    Calculate the center of a pixel cluster.

    :param cluster: List of (x, y) tuples
    :return: Tuple of (center_x, center_y)
    """
    if not cluster:
        return (0.0, 0.0)
    cx = sum(p[0] for p in cluster) / len(cluster)
    cy = sum(p[1] for p in cluster) / len(cluster)
    return (cx, cy)


def _validate_hotspot_structure(pixels: Any,
                                 cluster: list[tuple[int, int]],
                                 center_x: float,
                                 center_y: float,
                                 verbose: bool = False) -> bool:
    """
    Validate that a cluster has the proper hotspot structure: a bright white/gray
    center surrounded by a blue/purple ring.

    Based on the reference screenshots, the hotspot has:
    - A bright white/gray center circle (~5-15 pixels in diameter)
    - A blue/purple ring surrounding the center
    - Optionally more blue/purple glow beyond the ring

    This function checks that the cluster contains both center pixels and ring pixels,
    and that the center is roughly in the middle of the cluster.

    :param pixels: Loaded pixel array from PIL Image (img.load())
    :param cluster: List of (x, y) tuples of detected hotspot pixels
    :param center_x: Cluster center X coordinate
    :param center_y: Cluster center Y coordinate
    :param verbose: Print debug info
    :return: True if the cluster has a valid hotspot structure
    """
    if not cluster:
        return False

    # Classify each pixel in the cluster as center or ring.
    center_count = 0
    ring_count = 0
    center_positions: list[tuple[int, int]] = []
    ring_positions: list[tuple[int, int]] = []

    for px, py in cluster:
        pixel = pixels[px, py]
        if len(pixel) >= 3:
            r, g, b = pixel[0], pixel[1], pixel[2]
            if _is_hotspot_center_pixel(r, g, b):
                center_count += 1
                center_positions.append((px, py))
            elif _is_hotspot_ring_pixel(r, g, b):
                ring_count += 1
                ring_positions.append((px, py))

    if verbose:
        print(f"  Structure check: {center_count} center pixels, {ring_count} ring pixels "
              f"(total cluster: {len(cluster)})")

    # Must have both a center and a ring.
    if center_count < 3:
        if verbose:
            print("  Rejected: not enough bright center pixels (need at least 3)")
        return False

    if ring_count < 5:
        if verbose:
            print("  Rejected: not enough ring pixels (need at least 5)")
        return False

    # The center pixels should be clustered near the cluster center.
    # Calculate the center of the center pixels.
    if center_positions:
        center_cx = sum(p[0] for p in center_positions) / len(center_positions)
        center_cy = sum(p[1] for p in center_positions) / len(center_positions)
        # The center of center pixels should be within 10 pixels of the cluster center.
        center_dist = ((center_cx - center_x) ** 2 + (center_cy - center_y) ** 2) ** 0.5
        if center_dist > 10:
            if verbose:
                print(f"  Rejected: center pixels too far from cluster center ({center_dist:.1f}px)")
            return False

    # Check the size of the center region. Based on reference screenshots, the center
    # circle is roughly 5-15 pixels in diameter. We estimate the diameter from the
    # spread of center pixels.
    if len(center_positions) >= 2:
        max_x = max(p[0] for p in center_positions)
        min_x = min(p[0] for p in center_positions)
        max_y = max(p[1] for p in center_positions)
        min_y = min(p[1] for p in center_positions)
        center_diameter = max(max_x - min_x, max_y - min_y) + 1  # +1 for inclusive count

        # Allow ±25% tolerance around the expected size range (5-15 pixels).
        # Acceptable range: ~4 to ~19 pixels.
        if center_diameter < 4 or center_diameter > 19:
            if verbose:
                print(f"  Rejected: center diameter {center_diameter}px outside acceptable range (4-19)")
            return False

    # Check that the ring surrounds the center. We do this by checking that ring pixels
    # are, on average, further from the center pixel cluster than the center pixels themselves.
    if center_positions and ring_positions:
        center_cx = sum(p[0] for p in center_positions) / len(center_positions)
        center_cy = sum(p[1] for p in center_positions) / len(center_positions)

        avg_center_dist = sum(
            ((p[0] - center_cx) ** 2 + (p[1] - center_cy) ** 2) ** 0.5
            for p in center_positions
        ) / len(center_positions)

        avg_ring_dist = sum(
            ((p[0] - center_cx) ** 2 + (p[1] - center_cy) ** 2) ** 0.5
            for p in ring_positions
        ) / len(ring_positions)

        if verbose:
            print(f"  Avg center distance: {avg_center_dist:.1f}, avg ring distance: {avg_ring_dist:.1f}")

        # Ring pixels should be further from the center than center pixels on average.
        if avg_ring_dist <= avg_center_dist:
            if verbose:
                print("  Rejected: ring pixels not surrounding center")
            return False

    return True


def _distance_to_hint(cx: float, cy: float, hint_x: float, hint_y: float) -> float:
    """
    Calculate the Euclidean distance from a cluster center to a hint point.

    :param cx: Cluster center X
    :param cy: Cluster center Y
    :param hint_x: Hint point X
    :param hint_y: Hint point Y
    :return: Euclidean distance
    """
    return ((cx - hint_x) ** 2 + (cy - hint_y) ** 2) ** 0.5


def _is_orange_pixel(r: int, g: int, b: int,
                      red_min: int = 120, green_min: int = 50, green_max: int = 220,
                      blue_max: int = 10) -> bool:
    """
    Check whether an RGB pixel looks orange or golden-yellow (warm color with dominant red).

    The caption text in Vega Strike hotspots ranges from bright orange to golden-yellow.
    These broader thresholds catch both: orange (high R, medium G, low B) and
    golden-yellow (high R, high G, low B).

    :param r: Red channel value (0-255)
    :param g: Green channel value (0-255)
    :param b: Blue channel value (0-255)
    :param red_min: Minimum red channel value (default 120 for golden-yellow)
    :param green_min: Minimum green channel value (default 50)
    :param green_max: Maximum green channel value (default 220 for yellow)
    :param blue_max: Maximum blue channel value (default 100)
    :return: True if the pixel is orange or golden-yellow
    """
    return r >= red_min and green_min <= g <= green_max and b <= blue_max


def _is_green_pixel(r: int, g: int, b: int,
                     green_min: int = 120, red_max: int = 100,
                     blue_max: int = 100) -> bool:
    """
    Check whether an RGB pixel looks green (dominant green channel).

    The caption text in the hangar view can be green when no hotspot is hovered
    (e.g., "Landing Center").  Green has a high G value with lower R and B.

    :param r: Red channel value (0-255)
    :param g: Green channel value (0-255)
    :param b: Blue channel value (0-255)
    :param green_min: Minimum green channel value (default 120)
    :param red_max: Maximum red channel value (default 100)
    :param blue_max: Maximum blue channel value (default 100)
    :return: True if the pixel is green
    """
    return g >= green_min and r <= red_max and b <= blue_max


def _verify_caption_via_ocr(screenshot_path: str,
                            caption_text: str,
                            verbose: bool = False,
                            letterbox_x: int | None = None,
                            letterbox_width: int | None = None,
                            letterbox_y: int | None = None,
                            letterbox_height: int | None = None) -> bool:
    """
    Verify that the expected caption text appears in the bottom-left portion of the screenshot
    using OCR.  Hotspot captions appear in orange near the bottom-left of the screen when
    the mouse is hovering over the hotspot.

    The function first checks for orange-colored pixels in the caption region,
    then runs OCR on a tightly cropped area to find the expected text.

    :param screenshot_path: Path to the screenshot image file
    :param caption_text: Expected caption text (e.g. "Launch")
    :param verbose: Print debug info
    :param letterbox_x: Optional letterbox region X position in screenshot pixels.
    :param letterbox_width: Optional letterbox region width in screenshot pixels.
    :param letterbox_y: Optional letterbox region Y position in screenshot pixels.
    :param letterbox_height: Optional letterbox region height in screenshot pixels.
    :return: True if the caption text was found via OCR
    """
    try:
        img: ImageFile = Image.open(screenshot_path)
        img_w, img_h = img.size
        pixels = img.load()

        # Determine the caption search region bounds.
        # The caption sits near the bottom of the rendered game area, slightly to the left.
        # Horizontal: 20px left of the letterbox to 15% across the letterbox width.
        # Vertical: use the bottom 15% of the screenshot (the caption is always near
        # the bottom edge of the captured image, regardless of letterbox calculation).
        if (letterbox_x is not None and letterbox_width is not None):
            caption_x1 = max(0, letterbox_x - 20)
            caption_x2 = int(letterbox_x + letterbox_width * 0.15)
        else:
            # Fallback: use the full screenshot width.
            caption_x1 = 0
            caption_x2 = img_w
        # Vertical bounds: always use the bottom portion of the screenshot.
        # The caption text is rendered near the bottom edge of the game window,
        # which corresponds to the bottom of the screenshot.
        caption_y1 = int(img_h * 0.85)
        caption_y2 = img_h

        # Check for caption-colored pixels (orange or green) in the caption region
        # to confirm a caption is visible.  Orange appears when hovering a hotspot
        # (e.g., "Launch"), green appears when no hotspot is hovered (e.g., "Landing Center").
        orange_count = 0
        green_count = 0
        for y in range(caption_y1, caption_y2):
            for x in range(caption_x1, caption_x2):
                pixel = pixels[x, y]
                if len(pixel) >= 3:
                    r, g, b = pixel[0], pixel[1], pixel[2]
                    if _is_orange_pixel(r, g, b):
                        orange_count += 1
                    elif _is_green_pixel(r, g, b):
                        green_count += 1

        if verbose:
            print(f"Orange pixels in caption region: {orange_count}, green pixels: {green_count}")

        # Crop to the caption area (color image used above for caption pixel detection).
        cropped_color = img.crop((caption_x1, caption_y1, caption_x2, caption_y2))

        # Shrink the crop to the black-background area containing the caption text.
        # The caption text (in orange or green) sits on a small black background that is
        # clearly distinct from the surrounding hangar graphics. We find the black-background
        # bounds by starting from the caption-colored pixels and tracing outward.
        cropped_gray = cropped_color.convert('L')
        cropped_w, cropped_h = cropped_color.size
        cropped_pixels = cropped_color.load()

        # Find all caption-colored pixels (orange or green) in the cropped area to locate
        # the caption text.
        caption_pixels: list[tuple[int, int]] = []
        for y in range(cropped_h):
            for x in range(cropped_w):
                pixel = cropped_pixels[x, y]
                if len(pixel) >= 3:
                    r, g, b = pixel[0], pixel[1], pixel[2]
                    if _is_orange_pixel(r, g, b) or _is_green_pixel(r, g, b):
                        caption_pixels.append((x, y))

        if not caption_pixels:
            if verbose:
                print("No caption-colored pixels found in cropped caption area")
            # Fall back to the full crop
            cropped_gray = cropped_color.convert('L')
        else:
            # Find the upper-right-most caption pixel (max X, then min Y among those).
            max_caption_x = max(p[0] for p in caption_pixels)
            upper_right_caption = min(
                (p[1] for p in caption_pixels if p[0] == max_caption_x)
            )
            anchor_x = max_caption_x
            anchor_y = upper_right_caption

            # Helper: check if a pixel is black (dark background of the caption area).
            # The black background is very dark (all channels < 20), while the hangar
            # graphics outside are darker gray or have color variation.
            def _is_black_pixel(px: int, py: int) -> bool:
                if px < 0 or px >= cropped_w or py < 0 or py >= cropped_h:
                    return False  # out of bounds = not black (boundary reached)
                p = cropped_pixels[px, py]
                if len(p) >= 3:
                    return p[0] < 8 and p[1] < 8 and p[2] < 8
                return p[0] < 8

            # Find the upper-right corner of the black-background area.
            # Start from the upper-right-most orange pixel, move right until we find
            # the first non-black pixel, then step back left. Then move up until we
            # find the first non-black pixel, then step back down.
            # Step 1: move right from anchor to find the right edge of the black background
            right_edge_x = anchor_x + 1
            while right_edge_x + 1 < cropped_w and _is_black_pixel(right_edge_x + 1, anchor_y):
                right_edge_x += 1
            # Step 2: from the right edge, move up to find the top edge
            top_edge_y = anchor_y
            while top_edge_y - 1 >= 0 and _is_black_pixel(right_edge_x, top_edge_y - 1):
                top_edge_y -= 1
            # Upper-right corner of black background: (right_edge_x, top_edge_y)
            bbox_max_x = right_edge_x
            bbox_min_y = top_edge_y

            # Find the upper-left corner of the black-background area.
            # Start from the upper-left-most caption pixel (min X, then min Y among those).
            # Note: bbox_min_y comes from the top-right corner above, not here.
            # The top-left corner may extend to the very top of the cropped area.
            min_caption_x = min(p[0] for p in caption_pixels)
            upper_left_caption = min(
                (p[1] for p in caption_pixels if p[0] == min_caption_x)
            )
            anchor_x = min_caption_x
            anchor_y = upper_left_caption

            # Move left from anchor to find the left edge of the black background
            left_edge_x = anchor_x
            while left_edge_x - 1 >= 0 and _is_black_pixel(left_edge_x - 1, anchor_y):
                left_edge_x -= 1
            bbox_min_x = left_edge_x

            # Find the lower-left corner of the black-background area.
            # Start from the lower-left-most caption pixel (min X, then max Y among those).
            lower_left_caption = max(
                (p[1] for p in caption_pixels if p[0] == min_caption_x)
            )
            anchor_x = min_caption_x
            anchor_y = lower_left_caption

            # Move left from anchor to find the left edge
            left_edge_x_bottom = anchor_x
            while left_edge_x_bottom - 1 >= 0 and _is_black_pixel(left_edge_x_bottom - 1, anchor_y):
                left_edge_x_bottom -= 1
            # From the left edge, move down to find the bottom edge
            bottom_edge_y_left = anchor_y
            while bottom_edge_y_left + 1 < cropped_h and _is_black_pixel(left_edge_x_bottom, bottom_edge_y_left + 1):
                bottom_edge_y_left += 1
            bbox_min_x = min(bbox_min_x, left_edge_x_bottom)
            bbox_max_y = bottom_edge_y_left

            # Find the lower-right corner of the black-background area.
            # Start from the lower-right-most caption pixel (max X, then max Y among those).
            # Note: bbox_max_x comes from the top-right corner above, not here.
            # The bottom-right corner may extend to the very right edge of the cropped area.
            lower_right_caption = max(
                (p[1] for p in caption_pixels if p[0] == max_caption_x)
            )
            anchor_x = max_caption_x
            anchor_y = lower_right_caption

            # Move down from anchor to find the bottom edge
            bottom_edge_y_right = anchor_y
            while bottom_edge_y_right + 1 < cropped_h and _is_black_pixel(anchor_x, bottom_edge_y_right + 1):
                bottom_edge_y_right += 1
            bbox_max_y = max(bbox_max_y, bottom_edge_y_right)

            # Clamp bounds
            bbox_min_x = max(0, bbox_min_x)
            bbox_min_y = max(0, bbox_min_y)
            bbox_max_x = min(cropped_w - 1, bbox_max_x)
            bbox_max_y = min(cropped_h - 1, bbox_max_y)

            if verbose:
                print(f"Caption black-background bounding box: "
                      f"({bbox_min_x}, {bbox_min_y}) to ({bbox_max_x}, {bbox_max_y}), "
                      f"size {bbox_max_x - bbox_min_x + 1}x{bbox_max_y - bbox_min_y + 1}")

            # Re-crop to the tight black-background area
            cropped_color = cropped_color.crop((bbox_min_x, bbox_min_y, bbox_max_x + 1, bbox_max_y + 1))
            cropped_gray = cropped_color.convert('L')

        # Use Tesseract to find word-level bounding boxes
        data = pytesseract.image_to_data(cropped_gray, output_type=pytesseract.Output.DICT)

        all_words = []
        for i, text in enumerate(data['text']):
            t = text.strip().lower()
            if t:
                all_words.append(t)
        if verbose:
            print(f"OCR words in caption region: {all_words}")

        target = caption_text.lower()
        if fuzzy_match_search_for_single(caption_text, all_words, exact_match=False, clean_words=True, step_label=step_label):
            if verbose:
                print(f"'{step_label}': Caption verification passed: found '{target}' in caption region")
            return True

        if verbose:
            print(f"'{step_label}': Caption verification failed: '{target}' not found in caption region")
        return False
    except Exception as e:
        if verbose:
            print(f"Caption OCR error: {e}")
        return False


def find_hotspot_via_pixel_search(screenshot_path: str,
                                   window_x: int,
                                   window_y: int,
                                   window_width: int,
                                   window_height: int,
                                   caption_text: str,
                                   hint_window_x: float | None = None,
                                   hint_window_y: float | None = None,
                                   search_x_percent: float = 0.0,
                                   search_y_percent: float = 0.0,
                                   search_w_percent: float = 100.0,
                                   search_h_percent: float = 100.0,
                                   screen_width: int = 3840,
                                   screen_height: int = 2160,
                                   verbose: bool = False) -> tuple[int, int] | None:
    """
    Find a clickable hotspot by moving the mouse to the expected design position,
    then verifying the caption text appears in orange at the bottom-left.

    Hotspot blue pixels dim when the mouse is far away and brighten as it moves closer.
    Instead of scanning the entire window for dim blue pixels, this function uses the
    calculated design coordinates (hint position) to move the mouse close first, then
    confirms the correct hotspot by checking the orange caption text.

    On Wayland with HiDPI scaling, the screenshot is at native pixel resolution while
    window coordinates are logical.  The scale factor is computed from the screenshot
    and window dimensions, and applied when converting pixel positions to screen coords.

    If no hint position is provided, falls back to scanning for bright blue pixel clusters
    and trying each one until the caption matches.

    The algorithm (with hint):
    1. Move the mouse to the hint position to brighten the blue pixels and reveal the caption
    2. Wait briefly for the caption to appear
    3. Take a screenshot
    4. Verify the expected caption text appears in orange at the bottom-left via OCR
    5. Return the hint position as screen coordinates if verified

    The algorithm (without hint, fallback):
    1. Scan the search region for bright blue pixels
    2. Cluster nearby blue pixels together
    3. For each cluster: hover, screenshot, verify caption
    4. Return the first matching cluster's center, or None

    :param screenshot_path: Path to the screenshot image file (used for fallback scanning)
    :param window_x: Window X position on screen (logical pixels)
    :param window_y: Window Y position on screen (logical pixels)
    :param window_width: Logical window width from kdotool
    :param window_height: Logical window height from kdotool
    :param caption_text: Expected hotspot caption (e.g. "Launch") — mandatory for verification
    :param hint_window_x: Hint X in logical window coordinates (from design coords)
    :param hint_window_y: Hint Y in logical window coordinates (from design coords)
    :param search_x_percent: Starting X of search region as a percentage (0-100)
    :param search_y_percent: Starting Y of search region as a percentage (0-100)
    :param search_w_percent: Width of search region as a percentage (0-100)
    :param search_h_percent: Height of search region as a percentage (0-100)
    :param screen_width: Screen width in logical pixels (for mouse movement)
    :param screen_height: Screen height in logical pixels (for mouse movement)
    :param verbose: Print debug info
    :return: Tuple of (screen_x, screen_y) — center of the hotspot (logical pixels), or None
    """
    import tempfile

    # Read screenshot dimensions.
    img: ImageFile = Image.open(screenshot_path)
    img_w, img_h = img.size

    # Use the display scale from system config (kwinrc), not the estimated ratio.
    display_scale = get_display_scale(verbose=verbose)
    if display_scale <= 0:
        display_scale = 1.0
    left_border, top_border = estimate_decoration_offsets(
        img_w, img_h, window_width, window_height, verbose)

    # Compute the letterbox region in screenshot-space for caption OCR narrowing.
    # The letterbox is calculated from the client area (window * display_scale),
    # then mapped to screenshot-space by adding decoration offsets.
    client_w = int(window_width * display_scale)
    client_h = int(window_height * display_scale)
    lb = calculate_letterbox_region(0, 0, client_w, client_h)
    letterbox_x_screenshot = int(lb[0] + left_border)
    letterbox_y_screenshot = int(lb[1] + top_border)
    letterbox_width_screenshot = int(lb[2])
    letterbox_height_screenshot = int(lb[3])

    if verbose:
        print(f"Letterbox in screenshot: ({letterbox_x_screenshot}, {letterbox_y_screenshot}), "
              f"size {letterbox_width_screenshot}x{letterbox_height_screenshot}")

    # Primary strategy: use the hint position to move the mouse close, then verify caption
    if hint_window_x is not None and hint_window_y is not None:
        # The hint is in logical window coords.  Convert to screenshot-space by multiplying
        # by the display scale and adding the decoration offsets, then map to screen coords.
        hint_screenshot_x = hint_window_x * display_scale + left_border
        hint_screenshot_y = hint_window_y * display_scale + top_border
        hint_screen_x = int(window_x + hint_window_x)
        hint_screen_y = int(window_y + hint_window_y)

        if verbose:
            print(f"Moving mouse to hint position ({hint_screen_x}, {hint_screen_y}) to brighten hotspot...")

        # Move mouse to the hint position to trigger the hotspot caption
        move_mouse_to_position(hint_screen_x, hint_screen_y, screen_width, screen_height, verbose)
        time.sleep(1.0)  # Wait for caption to appear and blue pixels to brighten

        # Take a screenshot to capture the caption
        with tempfile.NamedTemporaryFile(suffix='.png', delete=False) as f:
            hover_screenshot_path = f.name

        try:
            if not take_screenshot(hover_screenshot_path, active_window_only=True, verbose=verbose):
                if verbose:
                    print("Failed to take hover screenshot")
            else:
                # Verify the caption text via OCR in the bottom-left area, narrowed to the
                # letterbox region so Tesseract doesn't get confused by other UI elements.
                if _verify_caption_via_ocr(hover_screenshot_path, caption_text, verbose=verbose,
                                           letterbox_x=letterbox_x_screenshot,
                                           letterbox_y=letterbox_y_screenshot,
                                           letterbox_width=letterbox_width_screenshot,
                                           letterbox_height=letterbox_height_screenshot):
                    if verbose:
                        print(f"Found hotspot at hint position ({hint_screen_x}, {hint_screen_y})")
                    return hint_screen_x, hint_screen_y
                else:
                    if verbose:
                        print(f"Caption verification failed at hint position, trying fallback...")
        finally:
            if os.path.exists(hover_screenshot_path):
                os.unlink(hover_screenshot_path)

    # Fallback strategy: scan for blue pixel clusters and try each one
    if verbose:
        print("Scanning for blue pixel clusters (fallback)...")

    pixels = img.load()

    # Calculate search region (in screenshot pixel space)
    crop_x1 = int(img_w * search_x_percent / 100)
    crop_y1 = int(img_h * search_y_percent / 100)
    crop_x2 = int(img_w * (search_x_percent + search_w_percent) / 100)
    crop_y2 = int(img_h * (search_y_percent + search_h_percent) / 100)

    if verbose:
        print(f"Searching for blue hotspot pixels in region: ({crop_x1}, {crop_y1}) to ({crop_x2}, {crop_y2})")

    # Find all hotspot indicator pixels in the search region.
    # Hotspot markers are blue-purple starbursts with a bright white/gray center.
    # We collect both the blue-dominant ring pixels and the bright center pixels
    # so the clustering algorithm captures the full marker shape.
    hotspot_pixels: list[tuple[int, int]] = []
    for y in range(crop_y1, crop_y2):
        for x in range(crop_x1, crop_x2):
            pixel = pixels[x, y]
            if len(pixel) >= 3:
                r, g, b = pixel[0], pixel[1], pixel[2]
                if _is_hotspot_ring_pixel(r, g, b) or _is_hotspot_center_pixel(r, g, b):
                    hotspot_pixels.append((x, y))

    if not hotspot_pixels:
        if verbose:
            print("No hotspot indicator pixels found in search region")
        return None

    if verbose:
        print(f"Found {len(hotspot_pixels)} hotspot indicator pixels")

    # Cluster hotspot pixels by proximity
    clusters = _cluster_blue_pixels(hotspot_pixels)
    if verbose:
        print(f"Found {len(clusters)} blue pixel cluster(s)")
        for i, cluster in enumerate(clusters):
            cx, cy = _cluster_center(cluster)
            print(f"  Cluster {i}: {len(cluster)} pixels, center ({cx:.1f}, {cy:.1f})")

    # Validate each cluster has the proper hotspot structure: bright center surrounded
    # by a blue/purple ring.  Reject clusters that are just random blue noise.
    valid_clusters = []
    for cluster in clusters:
        cx, cy = _cluster_center(cluster)
        if _validate_hotspot_structure(pixels, cluster, cx, cy, verbose=verbose):
            valid_clusters.append(cluster)
        else:
            if verbose:
                print(f"  Cluster ({cx:.1f}, {cy:.1f}) failed structure validation, skipping")

    if not valid_clusters:
        if verbose:
            print("No clusters passed structure validation")
        return None

    if verbose:
        print(f"{len(valid_clusters)} cluster(s) passed structure validation")

    # Convert hint to screenshot-space for distance comparison (if provided).
    # The hint is in logical window coords; multiply by display scale and add decoration offsets.
    hint_screenshot_x = hint_window_x * display_scale + left_border if hint_window_x is not None else None
    hint_screenshot_y = hint_window_y * display_scale + top_border if hint_window_y is not None else None

    # Sort clusters: by distance to hint (if hint provided) or by size (largest first)
    if hint_screenshot_x is not None and hint_screenshot_y is not None:
        clusters_with_dist = []
        for cluster in valid_clusters:
            cx, cy = _cluster_center(cluster)
            dist = _distance_to_hint(cx, cy, hint_screenshot_x, hint_screenshot_y)
            clusters_with_dist.append((dist, cluster))
            if verbose:
                print(f"  Cluster center ({cx:.1f}, {cy:.1f}) distance to hint: {dist:.1f}")
        clusters_with_dist.sort(key=lambda x: x[0])
        sorted_clusters = [cluster for _, cluster in clusters_with_dist]
    else:
        sorted_clusters = sorted(valid_clusters, key=len, reverse=True)

    if not sorted_clusters:
        if verbose:
            print("No suitable cluster found")
        return None

    # Try each cluster: hover, screenshot, verify caption.
    # Limit to 10 clusters to avoid spending minutes on splash-screen noise.
    max_clusters_to_try = 10
    for i, cluster in enumerate(sorted_clusters[:max_clusters_to_try]):
        avg_x, avg_y = _cluster_center(cluster)
        # Convert screenshot-space pixel position to logical screen coordinates.
        # Subtract decoration offsets to get client-area-relative position,
        # then divide by display scale to get logical window coords,
        # then add window screen position.
        client_x = avg_x - left_border
        client_y = avg_y - top_border
        screen_x = int(window_x + client_x / display_scale)
        screen_y = int(window_y + client_y / display_scale)

        if verbose:
            print(f"Trying cluster {i} at ({screen_x}, {screen_y})...")

        move_mouse_to_position(screen_x, screen_y, screen_width, screen_height, verbose)
        time.sleep(0.5)  # Wait for caption to appear

        with tempfile.NamedTemporaryFile(suffix='.png', delete=False) as f:
            hover_screenshot_path = f.name

        try:
            if not take_screenshot(hover_screenshot_path, active_window_only=True, verbose=verbose):
                if verbose:
                    print("Failed to take hover screenshot")
                continue

            if _verify_caption_via_ocr(hover_screenshot_path, caption_text, verbose=verbose,
                                       letterbox_x=letterbox_x_screenshot,
                                       letterbox_y=letterbox_y_screenshot,
                                       letterbox_width=letterbox_width_screenshot,
                                       letterbox_height=letterbox_height_screenshot):
                if verbose:
                    print(f"Found hotspot via cluster {i} at ({screen_x}, {screen_y})")
                return screen_x, screen_y
            else:
                if verbose:
                    print(f"Caption verification failed for cluster {i}, trying next...")
        finally:
            if os.path.exists(hover_screenshot_path):
                os.unlink(hover_screenshot_path)

    if verbose:
        print(f"Could not find hotspot with caption '{caption_text}'")
    return None
