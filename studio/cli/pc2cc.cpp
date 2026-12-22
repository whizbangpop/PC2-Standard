// SPDX-FileCopyrightText: 2026 whxpop
// SPDX-License-Identifier: Apache-2.0
// Command line front end to the same compiler that PC2 Studio uses.
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "pc2.h"
#include "unicode.h"

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (!(mode == "check" && argc == 3) && !(mode == "compile" && argc == 4) && !(mode == "format" && argc == 3)) {
        std::fprintf(stderr,
                     "PC2 1.0 compiler (Unicode %s)\n\n"
                     "  pc2cc check   FILE.pc2              report errors and warnings\n"
                     "  pc2cc compile FILE.pc2 OUT.pc2c     check, then write the compiled file\n"
                     "  pc2cc format  FILE.pc2              print the file as PC2 Studio would save it\n",
                     pc2::unicodeVersion());
        return 2;
    }
    std::ifstream in(argv[2], std::ios::binary);
    if (!in) {
        std::cerr << argv[2] << ": cannot open\n";
        return 2;
    }
    std::ostringstream data;
    data << in.rdbuf();
    pc2::Compiled result = pc2::compile(data.str());
    for (const pc2::Diagnostic& d : result.report.items)
        std::cerr << argv[2] << ":" << d.line << ": " << (d.isError() ? "error " : "warning ") << d.code << ": "
                  << d.message << "\n";
    if (mode == "format") {
        std::cout << pc2::writeDocument(result.doc);
        return 0;
    }
    if (!result.data) return 1;
    if (mode == "compile") {
        std::ofstream out(argv[3], std::ios::binary);
        out << *result.data;
        out.close();
        if (!out) {
            std::cerr << argv[3] << ": cannot write\n";
            return 2;
        }
    }
    return 0;
}
