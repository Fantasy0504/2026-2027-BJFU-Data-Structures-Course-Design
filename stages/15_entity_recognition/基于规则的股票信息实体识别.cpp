#include <cstddef>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>

namespace {

constexpr auto noMatch = std::string_view::npos;

std::size_t FindLiteralBF(std::string_view text, std::string_view literal, std::size_t pos) {
    if (literal.size() > text.size()) {
        return noMatch;
    }
    const std::size_t last = text.size() - literal.size();
    for (std::size_t start = pos; start <= last; ++start) {
        std::size_t matched = 0;
        while (matched < literal.size() && text[start + matched] == literal[matched]) {
            ++matched;
        }
        if (matched == literal.size()) {
            return start;
        }
    }
    return noMatch;
}

bool IsUtf8Continuation(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0u) == 0x80u;
}

std::size_t HanWidth(std::string_view bytes) {
    if (bytes.empty()) {
        return 0;
    }
    const auto first = static_cast<unsigned char>(bytes.front());
    std::size_t width;
    char32_t codepoint;
    if ((first & 0xF0u) == 0xE0u) {
        width = 3;
        codepoint = first & 0x0Fu;
    } else if (first >= 0xF0u && first <= 0xF4u) {
        width = 4;
        codepoint = first & 0x07u;
    } else {
        return 0;
    }
    if (bytes.size() < width) {
        return 0;
    }
    for (std::size_t index = 1; index < width; ++index) {
        if (!IsUtf8Continuation(bytes[index])) {
            return 0;
        }
        codepoint = (codepoint << 6) | (static_cast<unsigned char>(bytes[index]) & 0x3Fu);
    }
    if (width == 4 && codepoint < 0x10000) {
        return 0;
    }

    // Unicode 17.0 已分配的中日韩统一及兼容表意文字，含汉字数字〇。
    struct Range {
        char32_t first;
        char32_t last;
    };
    static constexpr Range hanRanges[] = {
        {0x3007, 0x3007}, {0x3400, 0x4DBF}, {0x4E00, 0x9FFF},
        {0xF900, 0xFA6D}, {0xFA70, 0xFAD9}, {0x20000, 0x2A6DF},
        {0x2A700, 0x2B81D}, {0x2B820, 0x2CEAD}, {0x2CEB0, 0x2EBE0},
        {0x2EBF0, 0x2EE5D}, {0x2F800, 0x2FA1D}, {0x30000, 0x3134A},
        {0x31350, 0x33479},
    };
    for (const auto& range : hanRanges) {
        if (codepoint >= range.first && codepoint <= range.last) {
            return width;
        }
    }
    return 0;
}

std::size_t HanRunEnd(std::string_view text, std::size_t start, std::size_t count) {
    for (std::size_t index = 0; index < count; ++index) {
        const std::size_t width = HanWidth(text.substr(start));
        if (width == 0) {
            return noMatch;
        }
        start += width;
    }
    return start;
}

std::size_t HanRunStart(std::string_view text, std::size_t end, std::size_t count) {
    for (std::size_t index = 0; index < count; ++index) {
        if (end == 0) {
            return noMatch;
        }
        std::size_t start = end - 1;
        while (start > 0 && IsUtf8Continuation(text[start])) {
            --start;
        }
        if (HanWidth(text.substr(start, end - start)) != end - start) {
            return noMatch;
        }
        end = start;
    }
    return end;
}

}  // namespace

// 从字节下标 pos 开始执行朴素匹配，返回首个匹配的字节下标。
int BF(const char* S, const char* T, int pos) {
    if (pos < 0) {
        return -1;
    }
    const auto match = FindLiteralBF(S, T, static_cast<std::size_t>(pos));
    if (match == noMatch || match > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        return -1;
    }
    return static_cast<int>(match);
}

// 用 BF 定位规则的字面部分，核对相邻的连续汉字并逐行输出。
bool EntityRecognition(const char* S, const char* T, std::ofstream& fout) {
    const std::string_view text(S);
    const std::string_view rule(T);
    const std::size_t firstStar = rule.find('*');
    if (firstStar == noMatch) {
        return false;
    }
    const std::size_t afterStars = rule.rfind('*') + 1;
    const std::size_t count = afterStars - firstStar;
    if (rule.substr(firstStar, count).find_first_not_of('*') != noMatch) {
        return false;
    }
    const auto prefix = rule.substr(0, firstStar);
    const auto suffix = rule.substr(afterStars);
    const auto anchor = prefix.empty() ? suffix : prefix;
    if (anchor.empty()) {
        return false;
    }

    bool found = false;
    for (auto hit = FindLiteralBF(text, anchor, 0); hit != noMatch;
         hit = FindLiteralBF(text, anchor, hit + 1)) {
        std::size_t begin;
        std::size_t end;
        if (prefix.empty()) {
            end = hit;
            begin = HanRunStart(text, end, count);
            if (begin == noMatch) {
                continue;
            }
        } else {
            begin = hit + prefix.size();
            end = HanRunEnd(text, begin, count);
            if (end == noMatch || text.compare(end, suffix.size(), suffix) != 0) {
                continue;
            }
        }
        fout << text.substr(begin, end - begin) << '\n';
        found = true;
    }
    return found;
}

// 本地独立版文件入口。
int main() {
    std::ifstream input("input.txt", std::ios::binary);
    if (!input) {
        std::cerr << "无法打开输入文件 input.txt\n";
        return 1;
    }
    std::string rule, text;
    if (!std::getline(input, rule) || !std::getline(input, text)) {
        std::cerr << "input.txt 应包含规则和待匹配文本两行\n";
        return 1;
    }
    if (rule.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        rule.erase(0, 3);
    }
    if (!rule.empty() && rule.back() == '\r') {
        rule.pop_back();
    }
    if (!text.empty() && text.back() == '\r') {
        text.pop_back();
    }

    std::ofstream output("result.txt", std::ios::binary);
    if (!output) {
        std::cerr << "无法打开输出文件 result.txt\n";
        return 1;
    }
    if (!EntityRecognition(text.c_str(), rule.c_str(), output)) {
        output << "无匹配\n";
    }
    output.close();
    if (!output) {
        std::cerr << "写入 result.txt 失败\n";
        return 1;
    }
    return 0;
}
