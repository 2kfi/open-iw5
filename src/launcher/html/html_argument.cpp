#include <std_include.hpp>
#include "html_argument.hpp"

html_argument::html_argument(VARIANT* val) : value_(val)
{
}

bool html_argument::is_empty() const
{
	return this->value_ == nullptr || this->value_->vt == VT_EMPTY;
}

bool html_argument::is_string() const
{
	if (this->is_empty()) return false;
	return this->value_->vt == VT_BSTR;
}

bool html_argument::is_number() const
{
	if (this->is_empty()) return false;
	return this->value_->vt == VT_I4;
}

bool html_argument::is_bool() const
{
	if (this->is_empty()) return false;
	return this->value_->vt == VT_BOOL;
}

std::string html_argument::get_string() const
{
	if (!this->is_string()) return {};

	const auto length = static_cast<int>(SysStringLen(this->value_->bstrVal));
	if (length == 0) return {};

	const auto required = WideCharToMultiByte(CP_UTF8, 0, this->value_->bstrVal, length, nullptr, 0,
	                                          nullptr, nullptr);
	if (required <= 0) return {};

	std::string result(static_cast<std::size_t>(required), '\0');
	WideCharToMultiByte(CP_UTF8, 0, this->value_->bstrVal, length, result.data(), required, nullptr, nullptr);
	return result;
}

int html_argument::get_number() const
{
	if (!this->is_number()) return 0;
	return this->value_->intVal;
}

bool html_argument::get_bool() const
{
	if (!this->is_bool()) return false;
	return this->value_->boolVal != FALSE;
}

void html_argument::set_string(const std::string& value) const
{
	if (!this->value_) return;

	VariantClear(this->value_);
	this->value_->vt = VT_EMPTY;

	const auto required = value.empty()
		? 0
		: MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0);
	if (!value.empty() && required <= 0) return;

	auto* wide = SysAllocStringLen(nullptr, static_cast<UINT>(required));
	if (!wide) return;

	if (required > 0)
	{
		MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), wide, required);
	}

	this->value_->vt = VT_BSTR;
	this->value_->bstrVal = wide;
}
