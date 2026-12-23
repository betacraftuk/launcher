#pragma once

#include <QString>
#include <QtGlobal>
#include <string>

#ifdef _WIN32
struct _EXCEPTION_POINTERS;
#endif

class CrashHandler {
public:
    static void install();

private:
    static void handleQtMessage(QtMsgType type, const QMessageLogContext &context, const QString &message);
    static void handleTerminate();
    static void writeLog(const char *text);

#ifdef _WIN32
    static long __stdcall handleException(_EXCEPTION_POINTERS *info);
    static void describeAddress(unsigned long long address, char *out, size_t size);
    static void writeMinidump(_EXCEPTION_POINTERS *info);

    static std::wstring _directory;
#else
    static void handleSignal(int signal);

    static int _logFd;
#endif
};
