#include "app.hpp"
int main(int argc, char **argv) {
    if (argc > 2 ||
        (argc == 2 && std::string_view(argv[1]) != "--background" &&
         std::string_view(argv[1]) != "--show" && std::string_view(argv[1]) != "--quit")) {
        g_print("Usage: waysaver [--background | --show | --quit]\n");
        return argc == 2 && std::string_view(argv[1]) == "--help" ? 0 : 1;
    }
    g_set_application_name("Waysaver");
    App program;
    return program.run(argc, argv);
}
