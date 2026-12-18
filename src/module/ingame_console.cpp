#include <std_include.hpp>
#include <loader/module_loader.hpp>
#include "game/game.hpp"
#include "command.hpp"
#include "scheduler.hpp"
#include <utils/hook.hpp>
#include <utils/string.hpp>
#include <utils/startup_diagnostics.hpp>
#include <algorithm>
#include <deque>
#include <mutex>
#include <string_view>

namespace
{
	constexpr wchar_t class_name[] = L"OpenIW5ConsoleOverlay";
	constexpr UINT refresh_message = WM_APP + 0x52;

	std::wstring widen(std::string_view text)
	{
		if (text.empty()) return {};
		auto count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(),
			static_cast<int>(text.size()), nullptr, 0);
		auto page = CP_UTF8;
		if (!count)
		{
			page = CP_ACP;
			count = MultiByteToWideChar(page, 0, text.data(),
				static_cast<int>(text.size()), nullptr, 0);
		}
		if (count <= 0) return {};
		std::wstring result(static_cast<std::size_t>(count), L' ');
		MultiByteToWideChar(page, 0, text.data(), static_cast<int>(text.size()),
			result.data(), count);
		return result;
	}

	struct search_data
	{
		DWORD pid;
		HWND result = nullptr;
		long long area = 0;
	};

	BOOL CALLBACK enumerate_windows(HWND window, LPARAM parameter)
	{
		auto& search = *reinterpret_cast<search_data*>(parameter);
		if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
		if (window == GetConsoleWindow()) return TRUE;
		DWORD pid = 0;
		GetWindowThreadProcessId(window, &pid);
		if (pid != search.pid) return TRUE;
		wchar_t name[128]{};
		GetClassNameW(window, name, 128);
		if (_wcsicmp(name, L"ConsoleWindowClass") == 0 ||
			_wcsicmp(name, class_name) == 0) return TRUE;
		if (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) return TRUE;
		RECT rect{};
		if (!GetWindowRect(window, &rect)) return TRUE;
		const auto width = static_cast<long long>(rect.right) - rect.left;
		const auto height = static_cast<long long>(rect.bottom) - rect.top;
		if (width < 320 || height < 200) return TRUE;
		if (width * height > search.area)
		{
			search.area = width * height;
			search.result = window;
		}
		return TRUE;
	}
}

class ingame_console final : public module
{
public:
	void post_load() override
	{
		active_ = this;
		if (!game::native::Conbuf_AppendText)
		{
			startup_diagnostics::write("Console overlay: no engine output function");
			active_ = nullptr;
			return;
		}
		output_hook_.create(game::native::Conbuf_AppendText, &append_stub);
		scheduler::loop([this] { update(); }, scheduler::pipeline::main, 100ms);
		startup_diagnostics::write("Console overlay initialized; press tilde to open");
	}

	void pre_destroy() override
	{
		closing_ = true;
		detach_host();
		destroy_overlay();
		output_hook_.clear();
		active_ = nullptr;
		if (font_) DeleteObject(font_);
		font_ = nullptr;
	}

private:
	static ingame_console* active_;
	utils::hook::detour output_hook_;
	HWND host_ = nullptr;
	HWND overlay_ = nullptr;
	WNDPROC previous_proc_ = nullptr;
	HFONT font_ = nullptr;
	std::mutex output_mutex_;
	std::deque<std::wstring> lines_;
	std::string pending_;
	std::deque<std::string> history_;
	std::string input_;
	std::size_t history_index_ = 0;
	std::size_t scroll_ = 0;
	bool has_history_index_ = false;
	bool open_ = false;
	bool closing_ = false;
	bool class_registered_ = false;
	bool thread_warning_ = false;

	static void append_stub(const char* message)
	{
		if (!active_) return;
		active_->capture(message);
		active_->output_hook_.invoke<void>(message);
	}

	void capture(const char* message)
	{
		if (!message) return;
		HWND overlay = nullptr;
		{
			std::lock_guard lock(output_mutex_);
			pending_.append(message);
			std::size_t pos = 0;
			while ((pos = pending_.find('\n')) != std::string::npos)
			{
				auto line = pending_.substr(0, pos);
				if (!line.empty() && line.back() == '\r') line.pop_back();
				lines_.push_back(widen(line));
				pending_.erase(0, pos + 1);
			}
			if (pending_.size() > 2048)
			{
				lines_.push_back(widen(pending_));
				pending_.clear();
			}
			while (lines_.size() > 1024) lines_.pop_front();
			overlay = overlay_;
		}
		if (overlay && IsWindow(overlay)) PostMessageW(overlay, refresh_message, 0, 0);
	}

	HWND find_host() const
	{
		search_data search{GetCurrentProcessId()};
		EnumWindows(enumerate_windows, reinterpret_cast<LPARAM>(&search));
		return search.result;
	}

	bool register_class()
	{
		if (class_registered_) return true;
		WNDCLASSEXW wc{};
		wc.cbSize = sizeof(wc);
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.lpfnWndProc = overlay_proc;
		wc.lpszClassName = class_name;
		wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
		if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
			return false;
		class_registered_ = true;
		return true;
	}

	bool attach_host(HWND window)
	{
		if (!window || !IsWindow(window)) return false;
		const auto thread = GetWindowThreadProcessId(window, nullptr);
		if (thread != GetCurrentThreadId())
		{
			if (!thread_warning_)
			{
				startup_diagnostics::write("Console overlay: game window is not owned by the main thread");
				thread_warning_ = true;
			}
			return false;
		}
		SetLastError(ERROR_SUCCESS);
		const auto old_proc = SetWindowLongPtrW(window, GWLP_WNDPROC,
			reinterpret_cast<LONG_PTR>(host_proc));
		if (!old_proc && GetLastError() != ERROR_SUCCESS) return false;
		host_ = window;
		previous_proc_ = reinterpret_cast<WNDPROC>(old_proc);
		thread_warning_ = false;
		if (!create_overlay())
		{
			detach_host();
			return false;
		}
		startup_diagnostics::write(utils::string::va("Console overlay attached to %p", window));
		return true;
	}

	bool create_overlay()
	{
		if (overlay_ && IsWindow(overlay_)) return true;
		if (!host_ || !register_class()) return false;
		overlay_ = CreateWindowExW(
			WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
			class_name, L"Open-IW5 Console", WS_POPUP,
			0, 0, 1, 1, host_, nullptr, GetModuleHandleW(nullptr), this);
		if (!overlay_) return false;
		SetLayeredWindowAttributes(overlay_, RGB(255, 0, 255), 232, LWA_COLORKEY | LWA_ALPHA);
		font_ = CreateFontW(18, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
		ShowWindow(overlay_, SW_HIDE);
		return true;
	}

	void detach_host()
	{
		if (host_ && IsWindow(host_) && previous_proc_ &&
			GetWindowLongPtrW(host_, GWLP_WNDPROC) == reinterpret_cast<LONG_PTR>(host_proc))
		{
			SetWindowLongPtrW(host_, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(previous_proc_));
		}
		host_ = nullptr;
		previous_proc_ = nullptr;
		open_ = false;
	}

	void destroy_overlay()
	{
		if (overlay_ && IsWindow(overlay_)) DestroyWindow(overlay_);
		overlay_ = nullptr;
	}

	void update()
	{
		if (closing_) return;
		if (!host_ || !IsWindow(host_))
		{
			detach_host();
			destroy_overlay();
			const auto candidate = find_host();
			if (candidate) attach_host(candidate);
		}
		else if (!overlay_ || !IsWindow(overlay_))
		{
			create_overlay();
		}
		if (!host_ || !overlay_ || !IsWindow(host_) || !IsWindow(overlay_)) return;
		if (IsIconic(host_) || !IsWindowVisible(host_))
		{
			ShowWindow(overlay_, SW_HIDE);
			return;
		}
		const auto foreground = GetForegroundWindow();
		if (!open_ || !foreground || GetAncestor(foreground, GA_ROOT) != host_)
		{
			ShowWindow(overlay_, SW_HIDE);
			return;
		}
		RECT client{};
		POINT origin{0, 0};
		if (!GetClientRect(host_, &client) || !ClientToScreen(host_, &origin)) return;
		const auto width = client.right - client.left;
		const auto height = client.bottom - client.top;
		if (width <= 0 || height <= 0) return;
		SetWindowPos(overlay_, HWND_TOPMOST, origin.x, origin.y, width, height,
			SWP_NOACTIVATE | SWP_SHOWWINDOW);
		InvalidateRect(overlay_, nullptr, FALSE);
	}

	void toggle()
	{
		open_ = !open_;
		scroll_ = 0;
		has_history_index_ = false;
		if (!overlay_ || !IsWindow(overlay_)) return;
		if (open_)
		{
			update();
			ShowWindow(overlay_, SW_SHOWNOACTIVATE);
			InvalidateRect(overlay_, nullptr, FALSE);
		}
		else ShowWindow(overlay_, SW_HIDE);
	}

	void handle_key(unsigned int key)
	{
		switch (key)
		{
		case VK_ESCAPE: toggle(); return;
		case VK_PRIOR: scroll_ = std::min<std::size_t>(scroll_ + 8, 1024); break;
		case VK_NEXT: scroll_ = scroll_ > 8 ? scroll_ - 8 : 0; break;
		case VK_UP: history_up(); break;
		case VK_DOWN: history_down(); break;
		case 'C':
			if (GetKeyState(VK_CONTROL) & 0x8000) input_.clear();
			break;
		default: break;
		}
		if (overlay_) InvalidateRect(overlay_, nullptr, FALSE);
	}

	void handle_char(wchar_t c)
	{
		if (c == L'`' || c == L'~') return;
		if (c == L'\r')
		{
			submit();
			return;
		}
		if (c == L'\b')
		{
			if (!input_.empty()) input_.pop_back();
		}
		else if (c >= 32 && c <= 126 && input_.size() < 255)
		{
			input_.push_back(static_cast<char>(c));
		}
		if (overlay_) InvalidateRect(overlay_, nullptr, FALSE);
	}

	void submit()
	{
		if (input_.empty()) return;
		const auto command_text = input_;
		history_.push_back(command_text);
		while (history_.size() > 64) history_.pop_front();
		has_history_index_ = false;
		input_.clear();
		{
			std::lock_guard lock(output_mutex_);
			lines_.push_back(L"> " + widen(command_text));
			while (lines_.size() > 1024) lines_.pop_front();
		}
		command::execute(command_text);
		if (overlay_) InvalidateRect(overlay_, nullptr, FALSE);
	}

	void history_up()
	{
		if (history_.empty()) return;
		if (!has_history_index_)
		{
			history_index_ = history_.size() - 1;
			has_history_index_ = true;
		}
		else if (history_index_ > 0) --history_index_;
		input_ = history_[history_index_];
	}

	void history_down()
	{
		if (!has_history_index_) return;
		if (history_index_ + 1 < history_.size())
		{
			++history_index_;
			input_ = history_[history_index_];
		}
		else
		{
			has_history_index_ = false;
			input_.clear();
		}
	}

	void paint(HWND window)
	{
		PAINTSTRUCT ps{};
		const auto dc = BeginPaint(window, &ps);
		RECT client{};
		GetClientRect(window, &client);
		const auto key_brush = CreateSolidBrush(RGB(255, 0, 255));
		FillRect(dc, &client, key_brush);
		DeleteObject(key_brush);
		const auto requested_panel_height = static_cast<int>(client.bottom) * 55 / 100;
		const auto panel_height = std::min(520, std::max(160, requested_panel_height));
		RECT panel{0, 0, client.right, panel_height};
		const auto panel_brush = CreateSolidBrush(RGB(18, 23, 30));
		FillRect(dc, &panel, panel_brush);
		DeleteObject(panel_brush);
		RECT input_panel{0, panel_height - 34, client.right, panel_height};
		const auto input_brush = CreateSolidBrush(RGB(30, 39, 50));
		FillRect(dc, &input_panel, input_brush);
		DeleteObject(input_brush);

		const auto old_font = SelectObject(dc, font_ ? font_ : GetStockObject(DEFAULT_GUI_FONT));
		SetBkMode(dc, TRANSPARENT);
		SetTextColor(dc, RGB(220, 230, 240));
		RECT heading{14, 8, client.right - 14, 30};
		DrawTextW(dc, L"Open-IW5 Console  |  ~ / ESC: close  |  PgUp/PgDn: scroll",
			-1, &heading, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);

		std::deque<std::wstring> snapshot;
		{
			std::lock_guard lock(output_mutex_);
			snapshot = lines_;
		}
		const auto line_height = 19;
		const auto top = 36;
		const auto bottom = panel_height - 38;
		const auto visible = static_cast<std::size_t>(std::max(0, (bottom - top) / line_height));
		const auto end = snapshot.size() > scroll_ ? snapshot.size() - scroll_ : 0;
		const auto start = end > visible ? end - visible : 0;
		auto y = top;
		for (auto i = start; i < end; ++i)
		{
			RECT line{14, y, client.right - 14, y + line_height};
			DrawTextW(dc, snapshot[i].c_str(), -1, &line,
				DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
			y += line_height;
		}

		SetTextColor(dc, RGB(255, 255, 255));
		RECT input_rect{14, panel_height - 32, client.right - 14, panel_height - 2};
		const auto prompt = L"> " + widen(input_) + L"|";
		DrawTextW(dc, prompt.c_str(), -1, &input_rect,
			DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
		SelectObject(dc, old_font);
		EndPaint(window, &ps);
	}

	static LRESULT CALLBACK overlay_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
	{
		auto* self = reinterpret_cast<ingame_console*>(GetWindowLongPtrW(window, GWLP_USERDATA));
		if (message == WM_NCCREATE)
		{
			const auto create = reinterpret_cast<CREATESTRUCTW*>(lp);
			self = static_cast<ingame_console*>(create->lpCreateParams);
			SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
		}
		if (!self) return DefWindowProcW(window, message, wp, lp);
		switch (message)
		{
		case WM_PAINT: self->paint(window); return 0;
		case WM_ERASEBKGND: return 1;
		case WM_NCHITTEST: return HTTRANSPARENT;
		case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
		case refresh_message: InvalidateRect(window, nullptr, FALSE); return 0;
		case WM_NCDESTROY: SetWindowLongPtrW(window, GWLP_USERDATA, 0); break;
		}
		return DefWindowProcW(window, message, wp, lp);
	}

	static LRESULT CALLBACK host_proc(HWND window, UINT message, WPARAM wp, LPARAM lp)
	{
		auto* self = active_;
		if (!self || window != self->host_ || !self->previous_proc_)
			return DefWindowProcW(window, message, wp, lp);
		if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN)
		{
			if (wp == VK_OEM_3)
			{
				if ((lp & (1LL << 30)) == 0) self->toggle();
				return 0;
			}
			if (self->open_)
			{
				self->handle_key(static_cast<UINT>(wp));
				return 0;
			}
		}
		else if (message == WM_CHAR && self->open_)
		{
			self->handle_char(static_cast<wchar_t>(wp));
			return 0;
		}
		else if (message == WM_SYSCHAR && self->open_)
		{
			return 0;
		}
		else if (message == WM_NCDESTROY)
		{
			const auto old_proc = self->previous_proc_;
			const auto result = CallWindowProcW(old_proc, window, message, wp, lp);
			self->host_ = nullptr;
			self->previous_proc_ = nullptr;
			self->open_ = false;
			return result;
		}
		return CallWindowProcW(self->previous_proc_, window, message, wp, lp);
	}
};

ingame_console* ingame_console::active_ = nullptr;

REGISTER_MODULE(ingame_console)
