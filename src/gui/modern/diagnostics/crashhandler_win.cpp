/*
 * SPDX-FileCopyrightText: 2026 Nextcloud GmbH and Nextcloud contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 */

#include "crashhandler.h"

#include <QDir>

#include <windows.h>

#include <dbghelp.h>
#pragma comment(lib, "dbghelp.lib")
#include <intrin.h>

#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <exception>

namespace OCC::Modern::CrashHandler
{

namespace
{

constexpr auto pathCapacity = 1024;
constexpr auto maxStackFrames = 96;
constexpr auto workerTimeoutMs = 60 * 1000;
constexpr DWORD fabricatedExceptionCode = 0xE04E4301; // "NC" + 1, used for crashes that are not SEH exceptions
constexpr auto miniDumpType =
    static_cast<MINIDUMP_TYPE>(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);

wchar_t s_crashDir[pathCapacity] = {};
wchar_t s_crashTextPath[pathCapacity] = {};
wchar_t s_dumpPath[pathCapacity] = {};
char s_sessionId[128] = {};
CrashCallback s_crashCallback = nullptr;
volatile LONG s_isHandlingCrash = 0;

struct CrashJob {
    EXCEPTION_POINTERS *exceptionPointers;
    const char *reason;
    DWORD crashingThreadId;
};

class CrashTextWriter
{
public:
    explicit CrashTextWriter(const wchar_t *path)
        : _handle(CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr))
    {
    }

    ~CrashTextWriter()
    {
        if (_handle != INVALID_HANDLE_VALUE) {
            FlushFileBuffers(_handle);
            CloseHandle(_handle);
        }
    }

    CrashTextWriter(const CrashTextWriter &) = delete;
    CrashTextWriter &operator=(const CrashTextWriter &) = delete;

    void print(const char *format, ...)
    {
        if (_handle == INVALID_HANDLE_VALUE) {
            return;
        }
        va_list arguments;
        va_start(arguments, format);
        const auto length = _vsnprintf_s(_buffer, sizeof(_buffer), _TRUNCATE, format, arguments);
        va_end(arguments);
        const auto bytes = length < 0 ? static_cast<DWORD>(strnlen(_buffer, sizeof(_buffer))) : static_cast<DWORD>(length);
        DWORD written = 0;
        WriteFile(_handle, _buffer, bytes, &written, nullptr);
    }

private:
    HANDLE _handle;
    char _buffer[2048] = {};
};

const char *exceptionName(const DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
        return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
        return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
    case EXCEPTION_DATATYPE_MISALIGNMENT:
        return "EXCEPTION_DATATYPE_MISALIGNMENT";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:
        return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_IN_PAGE_ERROR:
        return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_PRIV_INSTRUCTION:
        return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_STACK_OVERFLOW:
        return "EXCEPTION_STACK_OVERFLOW";
    case EXCEPTION_BREAKPOINT:
        return "EXCEPTION_BREAKPOINT";
    case 0xC0000374: // STATUS_HEAP_CORRUPTION
        return "STATUS_HEAP_CORRUPTION";
    case 0xC0000409: // STATUS_STACK_BUFFER_OVERRUN
        return "STATUS_STACK_BUFFER_OVERRUN";
    case 0xE06D7363:
        return "C++ exception";
    case fabricatedExceptionCode:
        return "fatal error";
    default:
        return "unknown exception";
    }
}

void writeStackTrace(CrashTextWriter &writer, const CONTEXT &crashContext, const DWORD crashingThreadId)
{
    const auto process = GetCurrentProcess();
    SymSetOptions(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
    if (!SymInitializeW(process, nullptr, TRUE)) {
        writer.print("stack: unavailable (SymInitialize failed with %lu)\n", GetLastError());
        return;
    }

    auto context = crashContext;
    STACKFRAME64 frame = {};
#if defined(_M_X64)
    const DWORD machine = IMAGE_FILE_MACHINE_AMD64;
    frame.AddrPC.Offset = context.Rip;
    frame.AddrFrame.Offset = context.Rbp;
    frame.AddrStack.Offset = context.Rsp;
#elif defined(_M_ARM64)
    const DWORD machine = IMAGE_FILE_MACHINE_ARM64;
    frame.AddrPC.Offset = context.Pc;
    frame.AddrFrame.Offset = context.Fp;
    frame.AddrStack.Offset = context.Sp;
#else
#error "Unsupported Windows architecture for the crash handler"
#endif
    frame.AddrPC.Mode = AddrModeFlat;
    frame.AddrFrame.Mode = AddrModeFlat;
    frame.AddrStack.Mode = AddrModeFlat;

    const auto thread = OpenThread(THREAD_ALL_ACCESS, FALSE, crashingThreadId);
    alignas(SYMBOL_INFO) static char symbolBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME * sizeof(char)];
    auto *const symbol = reinterpret_cast<SYMBOL_INFO *>(symbolBuffer);

    writer.print("stack:\n");
    for (auto frameIndex = 0; frameIndex < maxStackFrames; ++frameIndex) {
        if (!StackWalk64(machine, process, thread, &frame, &context, nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr)) {
            break;
        }
        const auto address = frame.AddrPC.Offset;
        if (address == 0) {
            break;
        }

        IMAGEHLP_MODULE64 module = {};
        module.SizeOfStruct = sizeof(module);
        const auto hasModule = SymGetModuleInfo64(process, address, &module) == TRUE;

        ZeroMemory(symbolBuffer, sizeof(symbolBuffer));
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = MAX_SYM_NAME;
        DWORD64 symbolDisplacement = 0;
        const auto hasSymbol = SymFromAddr(process, address, &symbolDisplacement, symbol) == TRUE;

        IMAGEHLP_LINE64 line = {};
        line.SizeOfStruct = sizeof(line);
        DWORD lineDisplacement = 0;
        const auto hasLine = SymGetLineFromAddr64(process, address, &lineDisplacement, &line) == TRUE;

        writer.print("#%02d 0x%016llx %s+0x%llx", frameIndex, address, hasModule ? module.ModuleName : "?", hasModule ? address - module.BaseOfImage : 0ULL);
        if (hasSymbol) {
            writer.print(" %s+0x%llx", symbol->Name, symbolDisplacement);
        }
        if (hasLine) {
            writer.print(" (%s:%lu)", line.FileName, line.LineNumber);
        }
        writer.print("\n");
    }

    if (thread) {
        CloseHandle(thread);
    }
    SymCleanup(process);
}

void writeCrashFiles(const CrashJob &job)
{
    CreateDirectoryW(s_crashDir, nullptr);

    const auto dumpFile = CreateFileW(s_dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    auto dumpWritten = false;
    if (dumpFile != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION exceptionInformation = {};
        exceptionInformation.ThreadId = job.crashingThreadId;
        exceptionInformation.ExceptionPointers = job.exceptionPointers;
        exceptionInformation.ClientPointers = FALSE;
        dumpWritten = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dumpFile, miniDumpType, &exceptionInformation, nullptr, nullptr) == TRUE;
        CloseHandle(dumpFile);
    }

    CrashTextWriter writer(s_crashTextPath);
    const auto *const record = job.exceptionPointers->ExceptionRecord;

    SYSTEMTIME now = {};
    GetSystemTime(&now);
    writer.print("time_utc: %04u-%02u-%02uT%02u:%02u:%02u.%03uZ\n", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond, now.wMilliseconds);
    writer.print("session: %s\n", s_sessionId);
    writer.print("process_id: %lu\n", GetCurrentProcessId());
    writer.print("thread_id: %lu\n", job.crashingThreadId);
    writer.print("exception: %s (0x%08lX)\n", exceptionName(record->ExceptionCode), record->ExceptionCode);
    if (job.reason) {
        writer.print("reason: %s\n", job.reason);
    }
    writer.print("address: 0x%016llx\n", reinterpret_cast<unsigned long long>(record->ExceptionAddress));

    HMODULE faultingModule = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(record->ExceptionAddress),
                           &faultingModule)) {
        char modulePath[MAX_PATH] = {};
        GetModuleFileNameA(faultingModule, modulePath, MAX_PATH);
        writer.print("module: %s+0x%llx\n",
                     modulePath,
                     reinterpret_cast<unsigned long long>(record->ExceptionAddress) - reinterpret_cast<unsigned long long>(faultingModule));
    }

    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
        const auto operation = record->ExceptionInformation[0];
        const auto *const operationName = operation == 0 ? "read" : operation == 1 ? "write" : "execute";
        writer.print("detail: %s of address 0x%016llx\n", operationName, static_cast<unsigned long long>(record->ExceptionInformation[1]));
    }
    writer.print("minidump: %s\n", dumpWritten ? minidumpFileName : "not written");

    writeStackTrace(writer, *job.exceptionPointers->ContextRecord, job.crashingThreadId);
}

void writeCrashFilesAndNotify(const CrashJob &job)
{
    writeCrashFiles(job);
    if (s_crashCallback) {
        s_crashCallback();
    }
}

DWORD WINAPI crashWorker(LPVOID parameter)
{
    writeCrashFilesAndNotify(*static_cast<CrashJob *>(parameter));
    return 0;
}

/** Writes the crash files from a fresh thread, so that a stack overflow does not prevent it. */
void handleCrash(EXCEPTION_POINTERS *exceptionPointers, const char *reason)
{
    if (InterlockedCompareExchange(&s_isHandlingCrash, 1, 0) != 0) {
        return;
    }
    auto job = CrashJob{exceptionPointers, reason, GetCurrentThreadId()};
    const auto worker = CreateThread(nullptr, 0, crashWorker, &job, 0, nullptr);
    if (worker) {
        WaitForSingleObject(worker, workerTimeoutMs);
        CloseHandle(worker);
    } else {
        writeCrashFilesAndNotify(job);
    }
}

[[noreturn]] void crashWithReason(const char *reason)
{
    CONTEXT context = {};
    RtlCaptureContext(&context);
    EXCEPTION_RECORD record = {};
    record.ExceptionCode = fabricatedExceptionCode;
    record.ExceptionAddress = _ReturnAddress();
    EXCEPTION_POINTERS pointers = {&record, &context};
    handleCrash(&pointers, reason);
    TerminateProcess(GetCurrentProcess(), fabricatedExceptionCode);
    std::abort();
}

LONG WINAPI unhandledExceptionFilter(EXCEPTION_POINTERS *exceptionPointers)
{
    handleCrash(exceptionPointers, nullptr);
    return EXCEPTION_EXECUTE_HANDLER;
}

void copyPath(wchar_t *target, const QString &path)
{
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    wcsncpy_s(target, pathCapacity, native.c_str(), _TRUNCATE);
}

}

void install(const QString &crashRoot, const QString &sessionId, CrashCallback crashCallback)
{
    QDir().mkpath(crashRoot);
    const auto crashDir = QDir(crashRoot).filePath(sessionId);
    copyPath(s_crashDir, crashDir);
    copyPath(s_crashTextPath, QDir(crashDir).filePath(QString::fromLatin1(crashTextFileName)));
    copyPath(s_dumpPath, QDir(crashDir).filePath(QString::fromLatin1(minidumpFileName)));
    strncpy_s(s_sessionId, sizeof(s_sessionId), sessionId.toLatin1().constData(), _TRUNCATE);
    s_crashCallback = crashCallback;

    SetUnhandledExceptionFilter(unhandledExceptionFilter);
    std::set_terminate([] {
        crashWithReason("std::terminate called (unhandled C++ exception or explicit terminate)");
    });
    _set_purecall_handler([] {
        crashWithReason("pure virtual function call");
    });
    _set_invalid_parameter_handler([](const wchar_t *, const wchar_t *, const wchar_t *, unsigned int, uintptr_t) {
        crashWithReason("invalid parameter passed to a C runtime function");
    });
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    signal(SIGABRT, [](int) {
        crashWithReason("abort() called (assertion or qFatal)");
    });
}

}
