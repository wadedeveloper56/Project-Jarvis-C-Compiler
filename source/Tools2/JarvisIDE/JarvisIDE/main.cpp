#include "platform/win32_dx11_shell.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previousInstance, LPWSTR commandLine, int showCommand)
{
    static_cast<void>(previousInstance);
    static_cast<void>(commandLine);

    Win32Dx11Shell shell;
    return shell.Run(instance, showCommand);
}
