// SPDX-License-Identifier: MIT
// Steam's text format, see vdf.h.

#include "library/vdf.h"

namespace {

class Reader {
public:
    explicit Reader(const QByteArray &text) : text(text) {}

    VdfNode node(int depth = 0) {
        VdfNode found;
        // deeper than any file of Steam: a broken one cannot exhaust the stack
        if (depth > 64)
            return found;
        QByteArray name;
        while (next(name)) {
            if (!quoted)
                return found;
            QByteArray value;
            if (!next(value))
                return found;
            VdfNode child;
            if (quoted)
                child.text = QString::fromUtf8(value);
            else if (value == "{")
                child = node(depth + 1);
            else
                return found;
            found.inside.insert(QString::fromUtf8(name).toLower(), child);
        }
        return found;
    }

private:
    bool next(QByteArray &token) {
        token.clear();
        while (at < text.size()) {
            const char c = text[at];
            if (c == '/' && text.mid(at, 2) == "//") {
                while (at < text.size() && text[at] != '\n')
                    ++at;
            } else if (c == '{' || c == '}') {
                token = QByteArray(1, c);
                quoted = false;
                ++at;
                return true;
            } else if (c == '"') {
                return string(token);
            } else {
                ++at;
            }
        }
        return false;
    }

    bool string(QByteArray &token) {
        quoted = true;
        for (++at; at < text.size(); ++at) {
            if (text[at] == '"') {
                ++at;
                return true;
            }
            if (text[at] == '\\' && at + 1 < text.size())
                ++at;
            token += text[at];
        }
        return false;
    }

    const QByteArray &text;
    qsizetype at = 0;
    bool quoted = false;
};

} // namespace

VdfNode parseVdf(const QByteArray &bytes) {
    return Reader(bytes).node();
}
