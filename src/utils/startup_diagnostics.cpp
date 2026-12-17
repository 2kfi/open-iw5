#include <std_include.hpp>

#include <DbgHelp.h>
#include <cstdio>
#include <cstring>
#include <atomic>

#include "startup_diagnostics.hpp"

#pragma comment(lib, "Dbghelp.lib")

namespace startup_diagnostics
{
	namespace
	{
		char log_path[MAX_PATH]{};
		char dump_directory[MAX_PATH]{};
		std::atomic<const char*> current_stage{"process_start"};
		std::atomic<const char*> current_mode{"unknown"};
		volatile LONG crash_in_progress = 0;

		void append_line(const char* line)
		{
			if (!log_path[0] || !line) return;

			const auto file = CreateFileA(log_path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
			                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file == INVALID_HANDLE_VALUE) return;

			DWORD written = 0;
			WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
			CloseHandle(file);
		}

		void install_exception_filter();

		LONG WINAPI unhandled_exception_filter(EXCEPTION_POINTERS* exception_pointers)
		{
			if (InterlockedCompareExchange(&crash_in_progress, 1, 0) != 0)
			{
				return EXCEPTION_CONTINUE_SEARCH;
			}

			const auto* record = exception_pointers ? exception_pointers->ExceptionRecord : nullptr;
			char message[1024]{};
			if (record)
			{
				sprintf_s(message, "UNHANDLED EXCEPTION: code=0x%08lX address=%p flags=0x%08lX parameters=%lu",
				          record->ExceptionCode, record->ExceptionAddress, record->ExceptionFlags,
				          record->NumberParameters);
			}
			else
			{
				strcpy_s(message, "UNHANDLED EXCEPTION: exception record unavailable");
			}
			write(message);

			if (dump_directory[0])
			{
				SYSTEMTIME now{};
				GetLocalTime(&now);

				char dump_path[MAX_PATH]{};
				sprintf_s(dump_path, "%s\\open-iw5-%s-%lu-%04u%02u%02u-%02u%02u%02u.dmp",
				          dump_directory, current_mode.load(std::memory_order_relaxed), GetCurrentProcessId(),
				          now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);

				const auto dump_file = CreateFileA(dump_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
				                                  FILE_ATTRIBUTE_NORMAL, nullptr);
				if (dump_file != INVALID_HANDLE_VALUE)
				{
					MINIDUMP_EXCEPTION_INFORMATION exception_info{};
					exception_info.ThreadId = GetCurrentThreadId();
					exception_info.ExceptionPointers = exception_pointers;
					exception_info.ClientPointers = FALSE;

					const auto dump_type = static_cast<MINIDUMP_TYPE>(
						MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules |
						MiniDumpWithIndirectlyReferencedMemory);
					const auto written = MiniDumpWriteDump(
						GetCurrentProcess(), GetCurrentProcessId(), dump_file, dump_type,
						exception_pointers ? &exception_info : nullptr, nullptr, nullptr);
					const auto error = written ? ERROR_SUCCESS : GetLastError();
					CloseHandle(dump_file);

					char dump_message[512]{};
					sprintf_s(dump_message, "Minidump %s: %s (error=%lu)",
					          written ? "written" : "failed", dump_path, error);
					write(dump_message);
				}
				else
				{
					char dump_message[512]{};
					sprintf_s(dump_message, "Unable to create minidump: %s (error=%lu)",
					          dump_path, GetLastError());
					write(dump_message);
				}
			}

			return EXCEPTION_EXECUTE_HANDLER;
		}

		void install_exception_filter()
		{
			SetUnhandledExceptionFilter(unhandled_exception_filter);
		}
	}

	void initialize()
	{
		char executable_path[MAX_PATH]{};
		const auto length = GetModuleFileNameA(nullptr, executable_path, MAX_PATH);
		if (length == 0 || length >= MAX_PATH)
		{
			return;
		}

		char* separator = std::strrchr(executable_path, '\\');
		if (!separator)
		{
			separator = std::strrchr(executable_path, '/');
		}
		if (!separator) return;
		*separator = '\0';

		sprintf_s(log_path, "%s\\logs\\open-iw5-startup.log", executable_path);
		sprintf_s(dump_directory, "%s\\minidumps", executable_path);

		char logs_directory[MAX_PATH]{};
		sprintf_s(logs_directory, "%s\\logs", executable_path);
		CreateDirectoryA(logs_directory, nullptr);
		CreateDirectoryA(dump_directory, nullptr);

		install_exception_filter();
		write("============================================================");
		write("Open-IW5 startup diagnostics initialized");

		char current_directory[MAX_PATH]{};
		if (GetCurrentDirectoryA(MAX_PATH, current_directory) > 0)
		{
			char context[2 * MAX_PATH]{};
			sprintf_s(context, "Working directory: %s", current_directory);
			write(context);
		}

		char command_line[2048]{};
		strncpy_s(command_line, sizeof(command_line), GetCommandLineA(), _TRUNCATE);
		char command_context[2300]{};
		sprintf_s(command_context, "Command line: %s", command_line);
		write(command_context);
	}

	void set_stage(const char* stage)
	{
		const auto* value = stage ? stage : "unknown";
		current_stage.store(value, std::memory_order_relaxed);
		install_exception_filter();

		char message[256]{};
		sprintf_s(message, "Stage: %s", value);
		write(message);
	}

	void set_mode(const char* mode)
	{
		const auto* value = mode ? mode : "unknown";
		current_mode.store(value, std::memory_order_relaxed);

		char message[128]{};
		sprintf_s(message, "Mode: %s", value);
		write(message);
	}

	void write(const char* message)
	{
		if (!message) return;

		SYSTEMTIME now{};
		GetLocalTime(&now);

		char line[2048]{};
		sprintf_s(line, "[%04u-%02u-%02u %02u:%02u:%02u.%03u] [pid=%lu] [tid=%lu] [mode=%s] [stage=%s] %s\r\n",
		          now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
		          now.wMilliseconds, GetCurrentProcessId(), GetCurrentThreadId(),
		          current_mode.load(std::memory_order_relaxed),
		          current_stage.load(std::memory_order_relaxed), message);
		append_line(line);
	}
}
