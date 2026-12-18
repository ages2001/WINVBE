/* FHDTEST - try the 1920x1080 panel mode without changing the saved
   desktop settings (Windows 2000 and later). */
#include <windows.h>

static const char title[] = "WINVBE - 1920x1080 test";
static DEVMODEA original, test, active;

static void fail(const char *message)
{
    MessageBoxA(NULL, message, title, MB_OK | MB_ICONERROR);
    ExitProcess(1);
}

void WINAPI start(void)
{
    char msg[256];
    BOOL matched;
    LONG rc;

    original.dmSize = sizeof(original);
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &original))
        fail("Cannot read the current display mode.");
    if (original.dmPelsWidth == 1920 && original.dmPelsHeight == 1080) {
        MessageBoxA(NULL, "The desktop is already at 1920x1080.", title, MB_OK);
        ExitProcess(0);
    }

    test.dmSize = sizeof(test);
    test.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
    test.dmPelsWidth = 1920;
    test.dmPelsHeight = 1080;
    test.dmBitsPerPel = original.dmBitsPerPel;
    test.dmDisplayFrequency = 60;
    if (ChangeDisplaySettingsA(&test, CDS_TEST) != DISP_CHANGE_SUCCESSFUL)
        fail("1920x1080 at 60 Hz is unavailable at the current colour depth. Check the 915 patch result in WINVBECF.");

    wsprintfA(msg, "Try 1920x1080 at %lu bits and 60 Hz for 10 seconds?\r\n\r\n"
              "The test will then switch back to %lux%lu. If the screen goes blank, wait for the test to finish.",
              test.dmBitsPerPel, original.dmPelsWidth, original.dmPelsHeight);
    if (MessageBoxA(NULL, msg, title, MB_OKCANCEL | MB_DEFBUTTON2) != IDOK) ExitProcess(0);

    rc = ChangeDisplaySettingsA(&test, 0);
    if (rc != DISP_CHANGE_SUCCESSFUL) {
        wsprintfA(msg, "Windows could not switch modes (error %ld).", rc);
        fail(msg);
    }
    Sleep(10000);
    active.dmSize = sizeof(active);
    matched = EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &active) &&
              active.dmPelsWidth == 1920 && active.dmPelsHeight == 1080 &&
              active.dmBitsPerPel == test.dmBitsPerPel;
    if (ChangeDisplaySettingsA(&original, 0) != DISP_CHANGE_SUCCESSFUL &&
        ChangeDisplaySettingsA(NULL, 0) != DISP_CHANGE_SUCCESSFUL)
        fail("Could not restore the desktop. Restart Windows to load the saved settings.");
    if (!matched) fail("Windows did not report the requested mode during the test.");
    MessageBoxA(NULL, "Windows reported 1920x1080. If the picture looked right, select that resolution in WINVBECF.",
                title, MB_OK);
    ExitProcess(0);
}
