#include <cymcp/ai.hpp>
#include <fstream>
int main(int argc, char** argv) {
    if (argc != 2) return 1;
    std::ofstream output(std::filesystem::u8path(argv[1]), std::ios::binary);
    output << cymcp::ProviderRegistry().describe().dump(2) << '\n';
    return output ? 0 : 1;
}
