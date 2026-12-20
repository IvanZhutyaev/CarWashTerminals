#include "colorschemeparser.h"
#include "type/array_t.h"
#include "type/bool_t.h"
#include "type/int_t.h"
#include "type/string_t.h"

#include <fstream>
#include <stdexcept>
#include <utility>

namespace {
std::string stripWhitespace(const std::string &line)
{
    std::string result;
    bool quoted = false;
    bool escaped = false;
    for (char ch : line) {
        if (ch == '"' && !escaped)
            quoted = !quoted;
        if (quoted || (ch != ' ' && ch != '\t' && ch != '\r'))
            result += ch;
        escaped = ch == '\\' && !escaped;
    }
    if (quoted)
        throw std::invalid_argument("Unterminated string");
    return result;
}

std::unique_ptr<cm::IType> scalar(const std::string &value)
{
    if (cm::string_t::isRawString(value))
        return std::make_unique<cm::string_t>(value);
    if (cm::int_t::isRawInt(value))
        return std::make_unique<cm::int_t>(value);
    if (cm::bool_t::isRawBool(value))
        return std::make_unique<cm::bool_t>(value);
    throw std::invalid_argument("Invalid configuration value");
}

void parseBlock(std::istream &input, cm::IComplexType &parent, std::size_t &lineNumber,
                const std::string &end = {})
{
    std::string line;
    while (std::getline(input, line)) {
        ++lineNumber;
        const auto first = line.find_first_not_of(" \t\r");
        if (first == std::string::npos || line[first] == '#')
            continue;
        line = stripWhitespace(line);
        if (!end.empty() && line == end)
            return;

        std::string key;
        if (parent.needKey()) {
            const auto pos = line.find('=');
            if (pos == std::string::npos || pos == 0)
                throw std::invalid_argument("Expected key=value at line " + std::to_string(lineNumber));
            key = line.substr(0, pos);
            line.erase(0, pos + 1);
        }

        std::unique_ptr<cm::IComplexType> child;
        if (line == cm::object_t::SYM_BEGIN())
            child = std::make_unique<cm::object_t>();
        else if (line == cm::array_t::SYM_BEGIN())
            child = std::make_unique<cm::array_t>();

        if (child) {
            parseBlock(input, *child, lineNumber, child->symEnd());
            parent.append(key, std::move(child));
        } else {
            parent.append(key, scalar(line));
        }
    }
    if (input.bad())
        throw std::runtime_error("Cannot read color scheme");
    if (!end.empty())
        throw std::invalid_argument("Expected '" + end + "' after line " + std::to_string(lineNumber));
}
} // namespace

ColorSchemeParser::ColorSchemeParser(const std::string &path) : path(path) {}

void ColorSchemeParser::setFilePath(const std::string &path)
{
    this->path = path;
}

void ColorSchemeParser::parse(std::istream &input)
{
    auto next = std::make_unique<cm::object_t>();
    std::size_t lineNumber = 0;
    parseBlock(input, *next, lineNumber);
    root = std::move(next);
}

int ColorSchemeParser::read(std::stringstream &buffer)
{
    buffer.clear();
    buffer.seekg(0);
    parse(buffer);
    return 0;
}

int ColorSchemeParser::read(const std::string &filePath)
{
    if (!filePath.empty())
        setFilePath(filePath);
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error("Cannot open color scheme");
    parse(input);
    return 0;
}
