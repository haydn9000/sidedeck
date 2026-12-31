#pragma once
#include <algorithm>
#include <string>

#include "timing.h"

// A line of text being written: the cursor, what is selected, and one step back. Places are bytes, and always between two letters.
namespace core {
class Editor {
public:
    Editor(std::string text = "") : text_(std::move(text)), at_(text_.size()), other_(at_) {}
    const std::string& text() const { return text_; }
    size_t at() const { return at_; }
    size_t from() const { return std::min(at_, other_); }  // what is selected
    size_t to() const { return std::max(at_, other_); }
    bool selected() const { return at_ != other_; }
    bool undoes() const { return undoes_; }

    void place(size_t at, bool more = false)  // the cursor. more: the selection reaches to there
    {
        at_ = std::min(at, text_.size());
        if (!more) other_ = at_;
    }
    void all() { const bool none = from() == 0 && to() == text_.size(); at_ = text_.size(); other_ = none ? at_ : 0; }  // a second time: nothing
    void word()  // the one at the cursor, or before it when that is behind a word
    {
        size_t a = at_, b = at_;
        while (a > 0 && text_[a - 1] != ' ') --a;
        while (b < text_.size() && text_[b] != ' ') ++b;
        other_ = a;
        at_ = b;
    }
    void turn() { std::swap(at_, other_); }  // the other end moves from now on
    bool put(char c, size_t most)  // in place of what is selected. False: it is full
    {
        if (!selected() && text_.size() >= most) return false;
        if (selected()) cut(); else undoes_ = false;
        text_.insert(at_, 1, c);
        other_ = ++at_;
        return true;
    }
    void erase()  // what is selected, or the letter before the cursor
    {
        if (selected()) { cut(); return; }
        std::string before = text_.substr(0, at_);
        dropLetter(before);
        if (before.size() == at_) return;
        text_ = before + text_.substr(at_);
        at_ = other_ = before.size();
        undoes_ = false;
    }
    void undo()  // the last time that something selected went away
    {
        if (!undoes_) return;
        text_ = old_;
        at_ = other_ = text_.size();
        undoes_ = false;
    }

private:
    void cut()
    {
        old_ = text_;
        undoes_ = true;
        const size_t a = from();
        text_.erase(a, to() - a);
        at_ = other_ = a;
    }
    std::string text_, old_;
    size_t at_, other_;  // the cursor, and the other end of the selection
    bool undoes_ = false;
};
}  // namespace core
