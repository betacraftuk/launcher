#include "CrashHandler.hpp"

#include <QDir>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>

#include "Logger.hpp"

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#else
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#if defined(__APPLE__) || defined(__GLIBC__)
#include <execinfo.h>
#define BETACRAFT_HAS_EXECINFO
#endif
#endif

#ifdef _WIN32
std::wstring CrashHandler::_directory;
#else
int CrashHandler::_logFd = -1;
#endif

void CrashHandler::install() {
    qInstallMessageHandler(&CrashHandler::handleQtMessage);
    std::set_terminate(&CrashHandler::handleTerminate);

#ifdef _WIN32
    _directory = QDir::toNativeSeparators(QDir::currentPath()).toStdWString() + L"\\";
    SetUnhandledExceptionFilter(&CrashHandler::handleException);
#else
    _logFd = open(QDir::current().absoluteFilePath("betacraft.log").toLocal8Bit().constData(), O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);

#ifdef BETACRAFT_HAS_EXECINFO
    void *warmup[1];
    backtrace(warmup, 1);
#endif

    static char altStack[64 * 1024];
    stack_t stack = {};
    stack.ss_sp = altStack;
    stack.ss_size = sizeof(altStack);
    sigaltstack(&stack, nullptr);

    struct sigaction action = {};
    action.sa_handler = &CrashHandler::handleSignal;
    action.sa_flags = SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&action.sa_mask);
    for (const int signal : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) {
        sigaction(signal, &action, nullptr);
    }
#endif
}

void CrashHandler::handleQtMessage(const QtMsgType type, const QMessageLogContext &, const QString &message) {
    const char *level = "debug";
    switch (type) {
    case QtInfoMsg:
        level = "info";
        break;
    case QtWarningMsg:
        level = "warning";
        break;
    case QtCriticalMsg:
        level = "critical";
        break;
    case QtFatalMsg:
        level = "fatal";
        break;
    default:
        break;
    }

    core::Logger::log("qt", "%: %", {level, message.toStdString()});
}

void CrashHandler::handleTerminate() {
    std::string message = "Terminating: ";
    if (const std::exception_ptr exception = std::current_exception()) {
        try {
            std::rethrow_exception(exception);
        } catch (const std::exception &e) {
            message += "uncaught exception: ";
            message += e.what();
        } catch (...) {
            message += "uncaught unknown exception";
        }
    } else {
        message += "std::terminate called without an exception";
    }
    message += "\n";

    writeLog(message.c_str());
    std::abort();
}

#ifdef _WIN32
void CrashHandler::writeLog(const char *text) {
    const std::wstring path = _directory + L"betacraft.log";
    const HANDLE file =
        CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(strlen(text)), &written, nullptr);
    CloseHandle(file);
}

void CrashHandler::describeAddress(const unsigned long long address, char *out, const size_t size) {
    HMODULE module = nullptr;
    char modulePath[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(static_cast<uintptr_t>(address)), &module)) {
        GetModuleFileNameA(module, modulePath, MAX_PATH);
    }
    const char *moduleName = strrchr(modulePath, '\\');
    moduleName = moduleName != nullptr ? moduleName + 1 : modulePath;
    const unsigned long long offset = address - reinterpret_cast<unsigned long long>(module);

    alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + 256];
    auto *symbol = reinterpret_cast<SYMBOL_INFO *>(symbolBuffer);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 255;
    DWORD64 displacement = 0;

    if (SymFromAddr(GetCurrentProcess(), address, &displacement, symbol)) {
        snprintf(out, size, "%s+0x%llx (%s+0x%llx)", moduleName, offset, symbol->Name, static_cast<unsigned long long>(displacement));
    } else {
        snprintf(out, size, "%s+0x%llx", moduleName, offset);
    }
}

void CrashHandler::writeMinidump(_EXCEPTION_POINTERS *info) {
    SYSTEMTIME time;
    GetLocalTime(&time);
    char name[64];
    snprintf(name, sizeof(name), "crash-%04u%02u%02u-%02u%02u%02u.dmp", time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute,
             time.wSecond);

    const std::wstring path = _directory + std::wstring(name, name + strlen(name));
    const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    MINIDUMP_EXCEPTION_INFORMATION exceptionInfo;
    exceptionInfo.ThreadId = GetCurrentThreadId();
    exceptionInfo.ExceptionPointers = info;
    exceptionInfo.ClientPointers = FALSE;
    const bool written =
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, MiniDumpNormal, &exceptionInfo, nullptr, nullptr);
    CloseHandle(file);

    char line[128];
    snprintf(line, sizeof(line), written ? "Crash dump written to %s\n" : "Failed to write crash dump %s\n", name);
    writeLog(line);
}

long __stdcall CrashHandler::handleException(_EXCEPTION_POINTERS *info) {
    const HANDLE process = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS);
    SymInitialize(process, nullptr, TRUE);

    const EXCEPTION_RECORD *record = info->ExceptionRecord;
    char where[MAX_PATH + 320];
    char line[sizeof(where) + 64];

    describeAddress(reinterpret_cast<unsigned long long>(record->ExceptionAddress), where, sizeof(where));
    snprintf(line, sizeof(line), "Fatal exception 0x%08lX at %s\n", static_cast<unsigned long>(record->ExceptionCode), where);
    writeLog(line);

    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
        const ULONG_PTR operation = record->ExceptionInformation[0];
        snprintf(line, sizeof(line), "Access violation %s 0x%llX\n",
                 operation == 0 ? "reading" : operation == 8 ? "executing" : "writing",
                 static_cast<unsigned long long>(record->ExceptionInformation[1]));
        writeLog(line);
    }

    CONTEXT context = *info->ContextRecord;
    STACKFRAME64 frame = {};
#if defined(_M_X64) || defined(__x86_64__)
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
#elif defined(_M_ARM64) || defined(__aarch64__)
    const DWORD machine = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrPC.Offset = context.Pc;
    frame.AddrFrame.Offset = context.Fp;
    frame.AddrStack.Offset = context.Sp;
#else
    const DWORD machine = IMAGE_FILE_MACHINE_I386;
    frame.AddrPC.Offset = context.Eip;
    frame.AddrFrame.Offset = context.Ebp;
    frame.AddrStack.Offset = context.Esp;
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;

    writeLog("Stack trace:\n");
    for (int i = 0; i < 64; ++i) {
        if (!StackWalk64(machine, process, GetCurrentThread(), &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64,
                         nullptr) ||
            frame.AddrPC.Offset == 0) {
            break;
        }
        describeAddress(frame.AddrPC.Offset, where, sizeof(where));
        snprintf(line, sizeof(line), "  #%02d %s\n", i, where);
        writeLog(line);
    }

    writeMinidump(info);
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
void CrashHandler::writeLog(const char *text) {
    if (_logFd < 0) {
        return;
    }
    ssize_t result = write(_logFd, text, strlen(text));
    (void) result;
}

void CrashHandler::handleSignal(const int signal) {
    const char *name = "unknown";
    switch (signal) {
    case SIGSEGV:
        name = "SIGSEGV";
        break;
    case SIGBUS:
        name = "SIGBUS";
        break;
    case SIGILL:
        name = "SIGILL";
        break;
    case SIGFPE:
        name = "SIGFPE";
        break;
    case SIGABRT:
        name = "SIGABRT";
        break;
    default:
        break;
    }

    char line[64];
    snprintf(line, sizeof(line), "Fatal signal %d (%s)\nStack trace:\n", signal, name);
    writeLog(line);

#ifdef BETACRAFT_HAS_EXECINFO
    if (_logFd >= 0) {
        void *frames[64];
        backtrace_symbols_fd(frames, backtrace(frames, 64), _logFd);
    }
#endif

    raise(signal);
}
#endif
