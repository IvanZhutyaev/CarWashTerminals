#ifndef COLORSCHEMEPARSER_H
#define COLORSCHEMEPARSER_H

#include "type/object_t.h"
#include <memory>
#include <sstream>
#include <string>

class ColorSchemeParser {
public:
    explicit ColorSchemeParser(const std::string &path = "");
    void setFilePath(const std::string &path);
    int read(std::stringstream &buffer);
    int read(const std::string &path = "");

    // Borrowed until the next successful read or destruction of the parser.
    cm::IType *rootObject() { return root.get(); }

private:
    void parse(std::istream &input);
    std::string path;
    std::unique_ptr<cm::object_t> root = std::make_unique<cm::object_t>();
};

#endif
