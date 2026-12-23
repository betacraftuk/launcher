#pragma once

#include <algorithm>
#include <cctype>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace stringutils {
static void splitKV(const std::string &src, const char deliminator, std::vector<std::string> &target) {
    const auto delimPos = src.find(deliminator);
    if (delimPos == std::string::npos) {
        return;
    }
    const auto key = src.substr(0, delimPos);
    const auto val = src.substr(delimPos + 1);
    target.push_back(key);
    target.push_back(val);
}

static void split(const std::string &src, const char deliminator, std::vector<std::string> &target) {
    std::istringstream stream(src);
    std::string current;

    while (getline(stream, current, deliminator)) {
        target.push_back(current);
    }
}

static void split(const std::string &src, const std::string &deliminators, std::vector<std::string> &target) {
    std::regex regEx("[" + deliminators + "]");
    std::sregex_token_iterator first{src.begin(), src.end(), regEx, -1}, last;
    target = std::vector<std::string>{first, last};
}

static bool starts_with(const std::string &str, const std::string &prefix) {
    return str.rfind(prefix, 0) == 0;
}

static bool ends_with(const std::string &value, const std::string &ending) {
    if (ending.size() > value.size()) {
        return false;
    }
    return std::equal(ending.rbegin(), ending.rend(), value.rbegin());
}

static bool replace(std::string &str, const std::string &from, const std::string &to) {
    const size_t start_pos = str.find(from);
    if (start_pos == std::string::npos)
        return false;

    str.replace(start_pos, from.length(), to);
    return true;
}

static bool is_number(const std::string &str) {
    return !str.empty() && std::all_of(str.begin(), str.end(), [](unsigned char ch) { return std::isdigit(ch); });
}

static bool version_less(const std::string &a, const std::string &b) {
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (std::isdigit(static_cast<unsigned char>(a[i])) && std::isdigit(static_cast<unsigned char>(b[j]))) {
            size_t ei = i, ej = j;
            while (ei < a.size() && std::isdigit(static_cast<unsigned char>(a[ei]))) ei++;
            while (ej < b.size() && std::isdigit(static_cast<unsigned char>(b[ej]))) ej++;
            const auto stripZeros = [](const std::string &n) {
                const auto pos = n.find_first_not_of('0');
                return pos == std::string::npos ? std::string("0") : n.substr(pos);
            };
            const auto na = stripZeros(a.substr(i, ei - i));
            const auto nb = stripZeros(b.substr(j, ej - j));
            if (na.size() != nb.size()) return na.size() < nb.size();
            if (na != nb) return na < nb;
            i = ei;
            j = ej;
            continue;
        }
        if (a[i] != b[j]) return a[i] < b[j];
        i++;
        j++;
    }
    return a.size() - i < b.size() - j;
}
} // namespace stringutils
