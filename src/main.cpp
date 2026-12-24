#include "Composition.h"

#include <iostream>
#include <string_view>

int main(int argc, char* argv[])
{
    const TheStars::Composition composition;
    const auto config = composition.CreateConfig();

    if (argc > 2 || (argc == 2 && std::string_view(argv[1]) != "--version"))
        return 2;

    std::cout << config.ProductName << ' ' << config.Version << '\n';
    return 0;
}
