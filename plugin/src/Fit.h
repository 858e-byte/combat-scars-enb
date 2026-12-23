// Procedural Combat Scars - the menu's items made to fit the window (0.9.51): a label too long goes on to the next line, a button is
// as wide as its words, what has no room beside goes below
// Copyright (C) 2026 nozarashi001
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Same names as ImGui's: Menu.cpp's UI is this namespace; what is not here is ImGui's own. Include the menu framework first.
#pragma once
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <string>

namespace PCS::Fit
{
	using namespace ImGuiMCP;
	namespace Im = ImGuiMCP;

	inline bool g_beside = false;  // the next item is wanted on the same line

	inline float Wide(const char* a_text) { return Im::CalcTextSize(a_text, nullptr, true).x; }
	inline float Gap() { return Im::GetFrameHeight() * 0.25f; }
	inline float ButtonFor(const char* a_text) { return Wide(a_text) + Im::GetFrameHeight() * 0.8f; }

	// on the same line if it was asked and there is room
	inline void Next(float a_need)
	{
		if (!g_beside)
			return;
		g_beside = false;
		Im::SameLine();
		if (Im::GetContentRegionAvail().x < a_need)
			Im::NewLine();
	}
	inline void SameLine() { g_beside = true; }
	inline void Separator()
	{
		g_beside = false;
		Im::Separator();
	}
	inline void SeparatorText(const char* a_text)
	{
		g_beside = false;
		Im::SeparatorText(a_text);
	}

	inline std::string Format(const char* a_fmt, va_list a_args)
	{
		va_list again;
		va_copy(again, a_args);
		const int n = std::vsnprintf(nullptr, 0, a_fmt, again);
		va_end(again);
		std::string out(static_cast<std::size_t>((std::max)(n, 0)), '\0');
		if (n > 0)
			std::vsnprintf(out.data(), out.size() + 1, a_fmt, a_args);
		return out;
	}
	template <class F>
	void Wrapped(const std::string& a_text, F&& a_draw)
	{
		Next(Im::CalcTextSize(a_text.c_str()).x);
		Im::PushTextWrapPos(0.0f);  // the window's edge
		a_draw(a_text.c_str());
		Im::PopTextWrapPos();
	}
	inline void Text(const char* a_fmt, ...)
	{
		va_list args;
		va_start(args, a_fmt);
		const auto text = Format(a_fmt, args);
		va_end(args);
		Wrapped(text, [](const char* t) { Im::Text("%s", t); });
	}
	inline void TextDisabled(const char* a_fmt, ...)
	{
		va_list args;
		va_start(args, a_fmt);
		const auto text = Format(a_fmt, args);
		va_end(args);
		Wrapped(text, [](const char* t) { Im::TextDisabled("%s", t); });
	}
	inline void TextColored(const ImVec4& a_colour, const char* a_fmt, ...)
	{
		va_list args;
		va_start(args, a_fmt);
		const auto text = Format(a_fmt, args);
		va_end(args);
		Wrapped(text, [&](const char* t) { Im::TextColored(a_colour, "%s", t); });
	}

	// a_size.x: at least
	inline bool Button(const char* a_label, const ImVec2& a_size = ImVec2{ 0.0f, 0.0f })
	{
		const float w = (std::max)(a_size.x, ButtonFor(a_label));
		Next(w);
		return Im::Button(a_label, ImVec2{ w, a_size.y });
	}
	// buttons in columns: all as wide as the longest, as many on a line as there is room for
	struct Grid
	{
		float width = 0;
		int   columns = 1;
		template <class F>
		Grid(int a_n, int a_most, float a_least, F&& a_name) :
			width(a_least)
		{
			for (int i = 0; i < a_n; ++i)
				width = (std::max)(width, ButtonFor(a_name(i)));
			const float gap = Im::GetFrameHeight() * 0.4f;  // the space between two, or a little more
			columns = std::clamp(static_cast<int>((Im::GetContentRegionAvail().x + gap) / (width + gap)), 1, a_most);
		}
		bool Button(int a_i, const char* a_label) const
		{
			if (a_i % columns)
				SameLine();
			return Fit::Button(a_label, ImVec2{ width, 0.0f });
		}
	};

	// a box or a round one, its words going on below when they are too long; the words can be clicked too
	template <class F>
	bool Ticked(const char* a_label, F&& a_draw)
	{
		const float need = Im::GetFrameHeight() + Gap() + Wide(a_label);
		Next(need);
		if (Im::GetContentRegionAvail().x >= need)
			return a_draw(a_label);
		bool hit = a_draw((std::string("##") + a_label).c_str());
		Im::SameLine();
		Im::PushTextWrapPos(0.0f);
		Im::AlignTextToFramePadding();
		Im::Text("%s", a_label);
		Im::PopTextWrapPos();
		return Im::IsItemClicked() || hit;
	}
	inline bool Checkbox(const char* a_label, bool* a_v)
	{
		const bool was = *a_v;
		if (!Ticked(a_label, [&](const char* l) { return Im::Checkbox(l, a_v); }))
			return false;
		*a_v = !was;
		return true;
	}
	inline bool RadioButton(const char* a_label, bool a_on)
	{
		return Ticked(a_label, [&](const char* l) { return Im::RadioButton(l, a_on); });
	}

	// a slider: its words beside it, on several lines when they are too long; above it when the window is too narrow for that
	template <class F>
	bool Slid(const char* a_label, F&& a_draw)
	{
		g_beside = false;
		const float beside = Im::GetContentRegionAvail().x - Im::CalcItemWidth() - Gap();
		const float words = Wide(a_label);
		if (words <= 0.0f || words <= beside)
			return a_draw(a_label);
		const auto hidden = std::string("##") + a_label;
		const auto say = [&]() {
			Im::PushTextWrapPos(0.0f);
			Im::Text("%s", a_label);
			Im::PopTextWrapPos();
		};
		if (beside < Im::GetFrameHeight() * 5.0f) {
			say();
			return a_draw(hidden.c_str());
		}
		const bool moved = a_draw(hidden.c_str());
		Im::SameLine();
		say();
		return moved;
	}
	inline bool SliderFloat(const char* a_label, float* a_v, float a_min, float a_max, const char* a_format)
	{
		return Slid(a_label, [&](const char* l) { return Im::SliderFloat(l, a_v, a_min, a_max, a_format); });
	}
	inline bool SliderInt(const char* a_label, int* a_v, int a_min, int a_max)
	{
		return Slid(a_label, [&](const char* l) { return Im::SliderInt(l, a_v, a_min, a_max); });
	}
}
