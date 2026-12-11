// Common entry point of the doctest tests.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

// --------------------------------------------------------------------------
int main(int argc, char** argv)
{
#ifdef _WIN32
    // Console in UTF-8: readable non-ASCII characters in messages.
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
    doctest::Context context;
    context.applyCommandLine(argc, argv);
    return context.run();
}
