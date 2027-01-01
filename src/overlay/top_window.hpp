#pragma once

struct ImVec2;

namespace vkBasalt
{
    // A window on top of everything that ignores the mouse. The pivot says which point of it is at the position, from 0 to 1
    void beginTopWindow(const char* name, const ImVec2& position, const ImVec2& pivot);
    void endTopWindow();
} // namespace vkBasalt
