#include "CyNativeABI.h"
#include <cymcp/core.hpp>
#include <dlfcn.h>
#include <fstream>
#include <iostream>
using namespace cymcp;
namespace {
void require(bool value, const char* message) { if (!value) throw std::runtime_error(message); }
int invoke(void*, const char*, const char*, const char*, const char*, CyNativeCancelled, void*, char*, uint32_t) { return -1; }
struct Library {
    void* handle = nullptr;
    void* service = nullptr;
    void* view = nullptr;
    decltype(&cyue_service_create) create;
    decltype(&cyue_service_destroy) destroy;
    decltype(&cyue_service_command) command;
    decltype(&cyue_string_free) release;
    decltype(&cyue_view_create) create_view;
    decltype(&cyue_view_destroy) destroy_view;
    template<class T> T symbol(const char* name) {
        auto result = reinterpret_cast<T>(dlsym(handle, name)); require(result != nullptr, name); return result;
    }
    explicit Library(const std::filesystem::path& path) {
        handle = dlopen(path.c_str(), RTLD_NOW | RTLD_GLOBAL);
        if (!handle) throw std::runtime_error(dlerror());
        create = symbol<decltype(create)>("cyue_service_create"); destroy = symbol<decltype(destroy)>("cyue_service_destroy");
        command = symbol<decltype(command)>("cyue_service_command"); release = symbol<decltype(release)>("cyue_string_free");
        create_view = symbol<decltype(create_view)>("cyue_view_create"); destroy_view = symbol<decltype(destroy_view)>("cyue_view_destroy");
    }
    ~Library() { if (view) destroy_view(view); if (service) destroy(service); if (handle) dlclose(handle); }
    void start(const std::filesystem::path& root) {
        CyNativeHost host{sizeof(CyNativeHost), 1, nullptr, invoke}; char* error = nullptr;
        auto config = Json{{"storage", path_utf8(root)}, {"project", path_utf8(root)}};
        service = create(config.dump().c_str(), &host, &error);
        if (!service) { std::string message = error ? error : "Service unavailable"; if (error) release(error); throw std::runtime_error(message); }
        view = create_view(service, R"({"automatic":false})", &error);
        if (!view) { std::string message = error ? error : "View unavailable"; if (error) release(error); throw std::runtime_error(message); }
    }
    Json call(Json request) { auto* text = command(service, request.dump().c_str()); auto result = parse_json(text); release(text); return result; }
};
}
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const auto root = std::filesystem::temp_directory_path() / ("cyue-elf-isolation-" + random_token(16));
    std::filesystem::create_directories(root);
    struct Cleanup { std::filesystem::path root; ~Cleanup() { std::filesystem::remove_all(root); } } cleanup{root};
    try {
        std::filesystem::copy_file(argv[1], root / "libProductAModel.so");
        std::filesystem::copy_file(argv[1], root / "libProductBModel.so");
        Library a(root / "libProductAModel.so"), b(root / "libProductBModel.so");
        require(a.create != b.create, "Renamed libraries must have distinct C entry points");
        a.start(root / "a"); b.start(root / "b");
        a.call({{"action", "writes"}, {"enabled", true}});
        require(a.call({{"action", "permissions"}}).at("writes") == true, "A enabled its mutations");
        require(b.call({{"action", "permissions"}}).at("writes") == false, "B must retain its independent permission gate");
        std::cout << "Two RTLD_GLOBAL copies retain independent SDK/SDL services and views\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
