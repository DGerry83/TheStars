#include "Composition.h"

#include <iostream>
#include <string_view>

int main(int argc, char* argv[])
{
    const TheStars::Composition composition;

    if (argc == 1)
    {
        return composition.RunGenerator(false);
    }

    if (argc == 2)
    {
        const std::string_view argument(argv[1]);
        if (argument == "--version")
        {
            std::cout << TheStars::ProductName << ' ' << TheStars::Version << '\n';
            return 0;
        }
        if (argument == "--smoke")
        {
            return composition.RunGenerator(true);
        }
    }

    std::cerr << "Usage: TheStarsGenerator [--version | --smoke]\n";
    return 2;
}
