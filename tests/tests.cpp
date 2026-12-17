
#include <catch2/catch_test_macros.hpp>           

#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

#include "../src/resource_core/resource_core.hpp"
namespace fs = std::filesystem;
using lab4::resource::FileHandle;
using lab4::resource::ResourceError;
using lab4::resource::ResourceManager;


static_assert(!std::is_copy_constructible_v<FileHandle>, "FileHandle must not be copyable");
static_assert(!std::is_copy_assignable_v<FileHandle>, "FileHandle must not be copy-assignable");
static_assert(std::is_nothrow_move_constructible_v<FileHandle>, "FileHandle move ctor must be noexcept");
static_assert(std::is_nothrow_move_assignable_v<FileHandle>, "FileHandle move assignment must be noexcept");
static_assert(std::is_base_of_v<std::runtime_error, ResourceError>,
              "ResourceError must derive from std::runtime_error");


struct TempDir {
    TempDir() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        dir = fs::temp_directory_path() / ("lab4_resource_test_" + std::to_string(stamp));
        fs::create_directories(dir);
    }

    ~TempDir() {
        std::error_code ec;
        fs::remove_all(dir, ec);
    }

    std::string path(const std::string& name) const { return (dir / name).string(); }

    std::string make_file(const std::string& name, const std::string& content = "") const {
        const std::string p = path(name);
        std::ofstream out(p, std::ios::binary);
        out << content;
        return p;
    }

    // Читает файл с диска независимо от тестируемой библиотеки
    static std::string slurp(const std::string& p) {
        std::ifstream in(p, std::ios::binary);
        std::ostringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    fs::path dir;
};


TEST_CASE("ResourceError carries message", "[resource_error]") {
    const ResourceError err("boom");
    REQUIRE(std::string(err.what()) == "boom");
}

TEST_CASE("ResourceError can be caught as std::exception", "[resource_error]") {
    REQUIRE_THROWS_AS(throw ResourceError("x"), std::exception);
}

// ===========================================================================
// FileHandle: создание и открытие
// ===========================================================================
TEST_CASE("FileHandle: default constructed is closed", "[filehandle]") {
    FileHandle h;
    REQUIRE_FALSE(h.is_open());
    REQUIRE(h.path().empty());
}

TEST_CASE_METHOD(TempDir, "FileHandle: constructor opens existing file", "[filehandle][open]") {
    const auto p = make_file("a.txt", "hello");
    FileHandle h(p);
    REQUIRE(h.is_open());
    REQUIRE(h.path() == p);
}

TEST_CASE_METHOD(TempDir, "FileHandle: constructor throws ResourceError when file is missing",
                 "[filehandle][open]") {
    // режим по умолчанию in|out не создаёт несуществующий файл
    REQUIRE_THROWS_AS(FileHandle(path("missing.txt")), ResourceError);
}

TEST_CASE_METHOD(TempDir, "FileHandle: error message contains path", "[filehandle][open]") {
    const auto p = path("missing.txt");
    try {
        FileHandle h(p);
        FAIL("exception expected");
    } catch (const ResourceError& e) {
        REQUIRE(std::string(e.what()).find(p) != std::string::npos);
    }
}

TEST_CASE_METHOD(TempDir, "FileHandle: constructor throws when directory does not exist",
                 "[filehandle][open]") {
    REQUIRE_THROWS_AS(FileHandle(path("no_such_dir/file.txt"), std::ios::out), ResourceError);
}

TEST_CASE_METHOD(TempDir, "FileHandle: out mode creates a new file", "[filehandle][open]") {
    const auto p = path("created.txt");
    REQUIRE_FALSE(fs::exists(p));
    {
        FileHandle h(p, std::ios::out);
        REQUIRE(h.is_open());
        h.write("data");
    }
    REQUIRE(fs::exists(p));
    REQUIRE(slurp(p) == "data");
}

TEST_CASE_METHOD(TempDir, "FileHandle: open() opens file", "[filehandle][open]") {
    const auto p = make_file("a.txt", "x");
    FileHandle h;
    h.open(p);
    REQUIRE(h.is_open());
    REQUIRE(h.path() == p);
}

TEST_CASE_METHOD(TempDir, "FileHandle: open() on missing file throws and leaves handle closed",
                 "[filehandle][open]") {
    FileHandle h;
    REQUIRE_THROWS_AS(h.open(path("missing.txt")), ResourceError);
    REQUIRE_FALSE(h.is_open());
    REQUIRE(h.path().empty());
}

TEST_CASE_METHOD(TempDir, "FileHandle: open() on already open handle switches file",
                 "[filehandle][open]") {
    const auto p1 = make_file("one.txt", "first");
    const auto p2 = make_file("two.txt", "second");
    FileHandle h(p1);
    h.open(p2);
    REQUIRE(h.is_open());
    REQUIRE(h.path() == p2);
    REQUIRE(h.read_all() == "second");
}

TEST_CASE_METHOD(TempDir, "FileHandle: failed reopen releases previous file", "[filehandle][open]") {
    const auto p = make_file("a.txt", "keep");
    FileHandle h(p);
    REQUIRE_THROWS_AS(h.open(path("missing.txt")), ResourceError);
    REQUIRE_FALSE(h.is_open());
    REQUIRE(slurp(p) == "keep");  // старый файл цел
}

// ===========================================================================
// FileHandle: close
// ===========================================================================
TEST_CASE_METHOD(TempDir, "FileHandle: close releases resource", "[filehandle][close]") {
    FileHandle h(make_file("a.txt", "x"));
    h.close();
    REQUIRE_FALSE(h.is_open());
    REQUIRE(h.path().empty());
}

TEST_CASE_METHOD(TempDir, "FileHandle: close is idempotent", "[filehandle][close]") {
    FileHandle h(make_file("a.txt", "x"));
    h.close();
    REQUIRE_NOTHROW(h.close());
    REQUIRE_FALSE(h.is_open());
}

TEST_CASE("FileHandle: close on default constructed handle is safe", "[filehandle][close]") {
    FileHandle h;
    REQUIRE_NOTHROW(h.close());
}

TEST_CASE_METHOD(TempDir, "FileHandle: can reopen after close", "[filehandle][close]") {
    const auto p = make_file("a.txt", "abc");
    FileHandle h(p);
    h.close();
    h.open(p);
    REQUIRE(h.is_open());
    REQUIRE(h.read_all() == "abc");
}

// ===========================================================================
// FileHandle: чтение и запись
// ===========================================================================
TEST_CASE_METHOD(TempDir, "FileHandle: read_all returns file content", "[filehandle][io]") {
    FileHandle h(make_file("a.txt", "hello\nworld"));
    REQUIRE(h.read_all() == "hello\nworld");
}

TEST_CASE_METHOD(TempDir, "FileHandle: read_all on empty file returns empty string", "[filehandle][io]") {
    FileHandle h(make_file("empty.txt"));
    REQUIRE(h.read_all().empty());
}

TEST_CASE_METHOD(TempDir, "FileHandle: read_all can be called repeatedly", "[filehandle][io]") {
    FileHandle h(make_file("a.txt", "same"));
    REQUIRE(h.read_all() == "same");
    REQUIRE(h.read_all() == "same");
}

TEST_CASE_METHOD(TempDir, "FileHandle: write appends to existing content", "[filehandle][io]") {
    FileHandle h(make_file("a.txt", "abc"));
    h.write("def");
    REQUIRE(h.read_all() == "abcdef");
}

TEST_CASE_METHOD(TempDir, "FileHandle: multiple writes are concatenated", "[filehandle][io]") {
    FileHandle h(make_file("a.txt"));
    h.write("one ");
    h.write("two ");
    h.write("three");
    REQUIRE(h.read_all() == "one two three");
}

TEST_CASE_METHOD(TempDir, "FileHandle: write, read, write still appends", "[filehandle][io]") {
    FileHandle h(make_file("a.txt"));
    h.write("A");
    REQUIRE(h.read_all() == "A");
    h.write("B");
    REQUIRE(h.read_all() == "AB");
}

TEST_CASE_METHOD(TempDir, "FileHandle: written data is on disk immediately", "[filehandle][io]") {
    const auto p = make_file("a.txt");
    FileHandle h(p);
    h.write("flushed");
    REQUIRE(slurp(p) == "flushed");
}

TEST_CASE_METHOD(TempDir, "FileHandle: writing empty string is harmless", "[filehandle][io]") {
    FileHandle h(make_file("a.txt", "x"));
    REQUIRE_NOTHROW(h.write(""));
    REQUIRE(h.read_all() == "x");
}

TEST_CASE("FileHandle: write on closed handle throws", "[filehandle][io]") {
    FileHandle h;
    REQUIRE_THROWS_AS(h.write("x"), ResourceError);
}

TEST_CASE("FileHandle: read on closed handle throws", "[filehandle][io]") {
    FileHandle h;
    REQUIRE_THROWS_AS(h.read_all(), ResourceError);
}

TEST_CASE_METHOD(TempDir, "FileHandle: read and write after close throw", "[filehandle][io]") {
    FileHandle h(make_file("a.txt"));
    h.close();
    REQUIRE_THROWS_AS(h.write("x"), ResourceError);
    REQUIRE_THROWS_AS(h.read_all(), ResourceError);
}

TEST_CASE_METHOD(TempDir, "FileHandle: write to read-only handle throws ResourceError",
                 "[filehandle][io]") {
    const auto p = make_file("ro.txt", "data");
    FileHandle h(p, std::ios::in);
    REQUIRE_THROWS_AS(h.write("more"), ResourceError);
    REQUIRE(slurp(p) == "data");
}

TEST_CASE_METHOD(TempDir, "FileHandle: remains usable after failed write", "[filehandle][io]") {
    FileHandle h(make_file("ro.txt", "data"), std::ios::in);
    REQUIRE_THROWS_AS(h.write("more"), ResourceError);
    REQUIRE(h.read_all() == "data");  // состояние потока сброшено
}

// ===========================================================================
// FileHandle: RAII (освобождение в деструкторе)
// ===========================================================================
TEST_CASE_METHOD(TempDir, "FileHandle: destructor keeps data and releases file", "[filehandle][raii]") {
    const auto p = make_file("a.txt");
    {
        FileHandle h(p);
        h.write("persisted");
    }
    REQUIRE(slurp(p) == "persisted");
    REQUIRE(fs::remove(p));  // на Windows упадёт, если файл остался открытым
}

TEST_CASE_METHOD(TempDir, "FileHandle: exception in scope still releases file", "[filehandle][raii]") {
    const auto p = make_file("a.txt");
    try {
        FileHandle h(p);
        h.write("before throw");
        throw std::runtime_error("unwind");
    } catch (const std::runtime_error&) {
    }
    REQUIRE(slurp(p) == "before throw");
    REQUIRE(fs::remove(p));
}

// ===========================================================================
// FileHandle: передача владения
// ===========================================================================
TEST_CASE_METHOD(TempDir, "FileHandle: move constructor transfers ownership", "[filehandle][move]") {
    const auto p = make_file("a.txt", "moved");
    FileHandle src(p);
    FileHandle dst(std::move(src));

    REQUIRE(dst.is_open());
    REQUIRE(dst.path() == p);
    REQUIRE(dst.read_all() == "moved");

    REQUIRE_FALSE(src.is_open());
    REQUIRE(src.path().empty());
}

TEST_CASE_METHOD(TempDir, "FileHandle: moved-from handle throws on use", "[filehandle][move]") {
    FileHandle src(make_file("a.txt"));
    FileHandle dst(std::move(src));
    REQUIRE_THROWS_AS(src.write("x"), ResourceError);
    REQUIRE_THROWS_AS(src.read_all(), ResourceError);
}

TEST_CASE_METHOD(TempDir, "FileHandle: move assignment transfers ownership", "[filehandle][move]") {
    const auto p = make_file("a.txt", "payload");
    FileHandle src(p);
    FileHandle dst;
    dst = std::move(src);

    REQUIRE(dst.is_open());
    REQUIRE(dst.path() == p);
    REQUIRE(dst.read_all() == "payload");
    REQUIRE_FALSE(src.is_open());
    REQUIRE(src.path().empty());
}

TEST_CASE_METHOD(TempDir, "FileHandle: move assignment closes previously owned file",
                 "[filehandle][move]") {
    const auto p1 = make_file("one.txt", "one");
    const auto p2 = make_file("two.txt", "two");
    FileHandle a(p1);
    FileHandle b(p2);

    a = std::move(b);

    REQUIRE(a.path() == p2);
    REQUIRE(a.read_all() == "two");
    REQUIRE_FALSE(b.is_open());
    REQUIRE(slurp(p1) == "one");  // первый файл корректно закрыт и не повреждён
}

TEST_CASE_METHOD(TempDir, "FileHandle: self move assignment keeps handle valid", "[filehandle][move]") {
    const auto p = make_file("a.txt", "self");
    FileHandle h(p);
    FileHandle& ref = h;  // чтобы не ловить предупреждение компилятора
    h = std::move(ref);
    REQUIRE(h.is_open());
    REQUIRE(h.path() == p);
    REQUIRE(h.read_all() == "self");
}

TEST_CASE_METHOD(TempDir, "FileHandle: moved handle still releases file in destructor",
                 "[filehandle][move]") {
    const auto p = make_file("a.txt");
    {
        FileHandle src(p);
        FileHandle dst(std::move(src));
        dst.write("via moved");
    }
    REQUIRE(slurp(p) == "via moved");
    REQUIRE(fs::remove(p));
}

TEST_CASE_METHOD(TempDir, "FileHandle: can be returned from function by value", "[filehandle][move]") {
    auto factory = [](const std::string& file) { return FileHandle(file); };
    const auto p = make_file("a.txt", "factory");
    FileHandle h = factory(p);
    REQUIRE(h.is_open());
    REQUIRE(h.read_all() == "factory");
}

// ===========================================================================
// ResourceManager
// ===========================================================================
TEST_CASE_METHOD(TempDir, "ResourceManager: get returns open handle", "[manager]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt", "hi");
    auto h = mgr.get(p);
    REQUIRE(h != nullptr);
    REQUIRE(h->is_open());
    REQUIRE(h->path() == p);
    REQUIRE(h->read_all() == "hi");
}

TEST_CASE_METHOD(TempDir, "ResourceManager: get throws ResourceError for missing file", "[manager]") {
    ResourceManager mgr;
    REQUIRE_THROWS_AS(mgr.get(path("missing.txt")), ResourceError);
}

TEST_CASE_METHOD(TempDir, "ResourceManager: failed get does not pollute cache", "[manager]") {
    ResourceManager mgr;
    const auto p = path("missing.txt");
    REQUIRE_THROWS_AS(mgr.get(p), ResourceError);
    REQUIRE_FALSE(mgr.is_cached(p));
    REQUIRE(mgr.cached_count() == 0u);
}

TEST_CASE_METHOD(TempDir, "ResourceManager: same path returns same handle", "[manager][shared]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    auto h1 = mgr.get(p);
    auto h2 = mgr.get(p);
    REQUIRE(h1 == h2);
    REQUIRE(h1.use_count() == 2);
}

TEST_CASE_METHOD(TempDir, "ResourceManager: different paths return different handles",
                 "[manager][shared]") {
    ResourceManager mgr;
    auto h1 = mgr.get(make_file("a.txt"));
    auto h2 = mgr.get(make_file("b.txt"));
    REQUIRE(h1 != h2);
    REQUIRE(h1->path() != h2->path());
}

TEST_CASE_METHOD(TempDir, "ResourceManager: shared handle sees writes from other owner",
                 "[manager][shared]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    auto writer = mgr.get(p);
    auto reader = mgr.get(p);
    writer->write("shared data");
    REQUIRE(reader->read_all() == "shared data");
}

TEST_CASE_METHOD(TempDir, "ResourceManager: is_cached true while handle alive", "[manager][cache]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    REQUIRE_FALSE(mgr.is_cached(p));
    auto h = mgr.get(p);
    REQUIRE(mgr.is_cached(p));
}

TEST_CASE_METHOD(TempDir, "ResourceManager: is_cached false for unknown path", "[manager][cache]") {
    ResourceManager mgr;
    REQUIRE_FALSE(mgr.is_cached(path("never_requested.txt")));
}

TEST_CASE_METHOD(TempDir, "ResourceManager: cache does not keep resource alive", "[manager][cache]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    std::weak_ptr<FileHandle> observer;
    {
        auto h = mgr.get(p);
        observer = h;
        REQUIRE_FALSE(observer.expired());
    }
    REQUIRE(observer.expired());  // кеш хранит weak_ptr, ресурс освобождён
    REQUIRE_FALSE(mgr.is_cached(p));
}

TEST_CASE_METHOD(TempDir, "ResourceManager: resource released only when last owner is gone",
                 "[manager][cache]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    auto h1 = mgr.get(p);
    auto h2 = mgr.get(p);

    h1.reset();
    REQUIRE(mgr.is_cached(p));
    REQUIRE(h2->is_open());

    h2.reset();
    REQUIRE_FALSE(mgr.is_cached(p));
}

TEST_CASE_METHOD(TempDir, "ResourceManager: get after release opens fresh handle", "[manager][cache]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt", "persist");
    {
        auto h = mgr.get(p);
        h->write("+more");
    }
    auto again = mgr.get(p);
    REQUIRE(again != nullptr);
    REQUIRE(again->is_open());
    REQUIRE(again->read_all() == "persist+more");
    REQUIRE(mgr.is_cached(p));
}

TEST_CASE_METHOD(TempDir, "ResourceManager: cached_count reflects live handles only", "[manager][cache]") {
    ResourceManager mgr;
    REQUIRE(mgr.cached_count() == 0u);

    auto a = mgr.get(make_file("a.txt"));
    REQUIRE(mgr.cached_count() == 1u);

    auto b = mgr.get(make_file("b.txt"));
    REQUIRE(mgr.cached_count() == 2u);

    a.reset();
    REQUIRE(mgr.cached_count() == 1u);

    b.reset();
    REQUIRE(mgr.cached_count() == 0u);
}

TEST_CASE_METHOD(TempDir, "ResourceManager: repeated get does not inflate cached_count",
                 "[manager][cache]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    auto h1 = mgr.get(p);
    auto h2 = mgr.get(p);
    auto h3 = mgr.get(p);
    REQUIRE(mgr.cached_count() == 1u);
}

TEST_CASE_METHOD(TempDir, "ResourceManager: cleanup keeps live handles", "[manager][cleanup]") {
    ResourceManager mgr;
    const auto live_path = make_file("live.txt", "live");
    const auto dead_path = make_file("dead.txt", "dead");

    auto live = mgr.get(live_path);
    mgr.get(dead_path).reset();  // сразу освобождаем

    mgr.cleanup();

    REQUIRE(mgr.is_cached(live_path));
    REQUIRE_FALSE(mgr.is_cached(dead_path));
    REQUIRE(mgr.cached_count() == 1u);
    REQUIRE(live->is_open());
    REQUIRE(live->read_all() == "live");
    REQUIRE(mgr.get(live_path) == live);  // тот же объект
}

TEST_CASE("ResourceManager: cleanup on empty manager is safe", "[manager][cleanup]") {
    ResourceManager mgr;
    REQUIRE_NOTHROW(mgr.cleanup());
    REQUIRE(mgr.cached_count() == 0u);
}

TEST_CASE_METHOD(TempDir, "ResourceManager: cleanup then get works for expired entry",
                 "[manager][cleanup]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt", "x");
    mgr.get(p).reset();
    mgr.cleanup();
    auto h = mgr.get(p);
    REQUIRE(h->is_open());
    REQUIRE(mgr.is_cached(p));
}

TEST_CASE_METHOD(TempDir, "ResourceManager: handle outlives manager", "[manager]") {
    const auto p = make_file("a.txt", "alive");
    std::shared_ptr<FileHandle> h;
    {
        ResourceManager mgr;
        h = mgr.get(p);
    }
    REQUIRE(h != nullptr);
    REQUIRE(h->is_open());
    REQUIRE(h->read_all() == "alive");
}

TEST_CASE_METHOD(TempDir, "ResourceManager: data written via manager handle persists on release",
                 "[manager]") {
    ResourceManager mgr;
    const auto p = make_file("a.txt");
    {
        auto h = mgr.get(p);
        h->write("from manager");
    }
    REQUIRE(slurp(p) == "from manager");
}

TEST_CASE_METHOD(TempDir, "ResourceManager: several files managed independently", "[manager]") {
    ResourceManager mgr;
    const auto pa = make_file("a.txt", "A");
    const auto pb = make_file("b.txt", "B");
    const auto pc = make_file("c.txt", "C");

    auto a = mgr.get(pa);
    auto b = mgr.get(pb);
    auto c = mgr.get(pc);
    REQUIRE(mgr.cached_count() == 3u);

    b.reset();
    REQUIRE(mgr.is_cached(pa));
    REQUIRE_FALSE(mgr.is_cached(pb));
    REQUIRE(mgr.is_cached(pc));
    REQUIRE(a->read_all() == "A");
    REQUIRE(c->read_all() == "C");
}