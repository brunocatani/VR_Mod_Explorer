#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace mod_explorer
{
    /**
     * A search line both keyboards type into. It is separate from ImGui's text field because clicking a key on the
     * keyboard panel would take focus from that field.
     * Holds UTF-8; the caret is always on a character boundary.
     */
    class TextLine
    {
    public:
        static constexpr std::size_t kMaximumBytes = 512;

        void insert(std::string_view text)
        {
            if (_text.size() + text.size() > kMaximumBytes) {
                return;
            }
            _text.insert(_caret, text);
            _caret += text.size();
        }

        void backspace()
        {
            if (_caret == 0) {
                return;
            }
            const auto start = previousBoundary(_caret);
            _text.erase(start, _caret - start);
            _caret = start;
        }

        void erase()
        {
            if (_caret < _text.size()) {
                _text.erase(_caret, nextBoundary(_caret) - _caret);
            }
        }

        void moveLeft() { if (_caret > 0) _caret = previousBoundary(_caret); }
        void moveRight() { if (_caret < _text.size()) _caret = nextBoundary(_caret); }
        void moveHome() { _caret = 0; }
        void moveEnd() { _caret = _text.size(); }

        void clear()
        {
            _text.clear();
            _caret = 0;
        }

        [[nodiscard]] const std::string& text() const noexcept { return _text; }
        [[nodiscard]] std::size_t caret() const noexcept { return _caret; }

    private:
        [[nodiscard]] bool continuation(std::size_t index) const noexcept
        {
            return (static_cast<unsigned char>(_text[index]) & 0xC0) == 0x80;
        }

        [[nodiscard]] std::size_t previousBoundary(std::size_t index) const noexcept
        {
            do { --index; } while (index > 0 && continuation(index));
            return index;
        }

        [[nodiscard]] std::size_t nextBoundary(std::size_t index) const noexcept
        {
            do { ++index; } while (index < _text.size() && continuation(index));
            return index;
        }

        std::string _text;
        std::size_t _caret{ 0 };
    };
}
