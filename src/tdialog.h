/* Themed message and question dialogs: dark by default, following the app's theme, in place of Windows'
 * message box and task dialog (always light). Plain C (compiles as C++ too), GDI only, no extra libraries.
 *
 * Keyboard: Tab and arrows move the focus, Enter or Space presses the focused button, Esc and the close box give
 * the cancel id, Ctrl+C copies the text. Tests: WM_COMMAND with a button id presses it; WM_COPY copies the text.
 * The dialog's window class is "TDialog". */
#pragma once
#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct TdButton {
    int id;
    const wchar_t *label;
    const wchar_t *detail; /* non-NULL: a large choice row (title + one-line explanation) above the footer */
    int style;             /* TD_NORMAL, TD_PRIMARY or TD_DANGER */
} TdButton;

enum { TD_NORMAL = 0, TD_PRIMARY = 1, TD_DANGER = 2 };

/* dark: 1 dark, 0 light. text_scale: 1.0 = Segoe UI 9 pt at the Windows scale (the app's Text size). */
void td_set_style(int dark, float text_scale);

/* Shows a modal dialog over owner (or centered on the screen) and returns the pressed id, or cancel_id.
 * heading and text may be NULL. check_text non-NULL adds a check box; *check holds its state in and out. */
int td_show(HWND owner, const wchar_t *title, const wchar_t *heading, const wchar_t *text, const TdButton *buttons,
            int n, int default_id, int cancel_id, const wchar_t *check_text, int *check);

/* Drop-in for MessageBoxW: MB_OK, MB_OKCANCEL, MB_YESNO, MB_YESNOCANCEL, MB_RETRYCANCEL, MB_ABORTRETRYIGNORE and
 * MB_DEFBUTTON2/3. Returns IDOK, IDCANCEL, IDYES, IDNO, IDRETRY, IDABORT or IDIGNORE like MessageBoxW. */
int td_message_box(HWND owner, const wchar_t *text, const wchar_t *title, UINT type);

/* The buttons td_message_box shows for a MessageBox type (for tests). Returns the count, fills ids (up to 3). */
int td_buttons_for_type(UINT type, int ids[3], int *default_id, int *cancel_id);

#ifdef __cplusplus
}
#endif
