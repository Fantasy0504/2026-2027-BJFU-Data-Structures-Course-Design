// 仅在 VS Code 本地编译时链接，让 Windows 控制台使用 UTF-8。
#ifdef _WIN32
#include <windows.h>
__attribute__((constructor)) void setupCourseConsoleUtf8()
{
    SetConsoleCP(CP_UTF8);
    SetConsoleOutputCP(CP_UTF8);
}
#endif
