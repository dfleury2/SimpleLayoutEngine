import os

from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout
from conan.tools.files import copy


class SimpleLayoutEngineConan(ConanFile):
    name = "simple-layout-engine"
    version = "0.1"
    license = "MIT"
    description = "SimpleLayout: engine of the .layout language (parsing, checking, flex), Dear ImGui and SVG outputs"
    package_type = "static-library"
    settings = "os", "compiler", "build_type", "arch"
    # with_viewer: sle-viewer viewer (bin/) and tests of the examples; private CLI11 dependency.
    # with_player: interactive sle-player player (bin/); requires with_sdl3 or with_glfw.
    # with_editor: sle-editor editor (bin/); requires with_sdl3 or with_glfw.
    # with_sdl3, with_glfw: backends of Engine::run() (sle::Backend), compiled in sle::sle.
    options = {"with_viewer": [True, False], "with_player": [True, False],
               "with_editor": [True, False],
               "with_sdl3": [True, False], "with_glfw": [True, False]}
    default_options = {"with_viewer": True, "with_player": True, "with_editor": True,
                       "with_sdl3": True, "with_glfw": True}
    generators = "CMakeConfigDeps"

    exports_sources = "LICENSE", "CMakeLists.txt", "sources/*", "examples/*", "tutorial/*"

    def configure(self):
        if self.options.with_sdl3:
            # The core compiles the SDL_Renderer backend of ImGui itself; the SDL3 binding comes from the
            # package.
            self.options["imgui"].with_sdl3_binding = True

    def validate(self):
        if self.options.with_player and not (self.options.with_sdl3 or self.options.with_glfw):
            raise ConanInvalidConfiguration("with_player=True requires with_sdl3=True or with_glfw=True")
        if self.options.with_editor and not (self.options.with_sdl3 or self.options.with_glfw):
            raise ConanInvalidConfiguration("with_editor=True requires with_sdl3=True or with_glfw=True")

    def layout(self):
        cmake_layout(self)

        # Editable mode (conan editable add .): consumers directly use the headers of the sources and the
        # library of the build folder (build/<config>, see sources/cmake/simple-layout.cmake). cmake_layout
        # sets self.cpp.build.libdirs to this same folder, relative to self.folders.build: <config> in
        # multi-configuration (build/), "." in single-configuration (build/<config>).
        # The exact location of the library is declared (location + type): otherwise CMakeConfigDeps looks for
        # it on disk during the `conan install` of the consumer and fails ("Cannot obtain 'location'") as long
        # as the engine is not compiled in that configuration.
        library = f"{self.name}.lib" if self.settings.compiler == "msvc" else f"lib{self.name}.a"
        self.cpp.source.includedirs = [f"sources/libraries/{self.name}/include"]
        self.cpp.build.type = "static-library"
        self.cpp.build.location = os.path.join(self.cpp.build.libdirs[0], library)

    def requirements(self):
        self.requires("fmt/12.2.0")
        self.requires("nlohmann_json/3.12.0", transitive_headers=True)
        self.requires("imgui/1.93.0", transitive_headers=True)
        self.requires("freetype/2.15.0")
        self.requires("stb/cci.20261021")
        self.requires("cpp-peglib/1.9.1")

        if self.options.with_viewer or self.options.with_player or self.options.with_editor:
            self.requires("cli11/2.7.2", visible=False)

        if self.options.with_sdl3:
            self.requires("sdl/3.4.16")

        if self.options.with_glfw:
            self.requires("glfw/3.4")
            self.requires("opengl/system")

    def build_requirements(self):
        # Unit tests (header only; not a dependency of the product)
        self.test_requires("doctest/2.5.3")

    def generate(self):
        tc = CMakeToolchain(self)
        tc.variables["SIMPLE_LAYOUT_BUILD_TESTS"] = not self.conf.get("tools.build:skip_test", default=False)
        tc.variables["SIMPLE_LAYOUT_BUILD_VIEWER"] = bool(self.options.with_viewer)
        tc.variables["SIMPLE_LAYOUT_BUILD_PLAYER"] = bool(self.options.with_player)
        tc.variables["SIMPLE_LAYOUT_BUILD_EDITOR"] = bool(self.options.with_editor)
        tc.variables["SIMPLE_LAYOUT_WITH_SDL3"] = bool(self.options.with_sdl3)
        tc.variables["SIMPLE_LAYOUT_WITH_GLFW"] = bool(self.options.with_glfw)
        if self.options.with_sdl3 or self.options.with_glfw:
            # Sources of the ImGui backends provided by the package (res/bindings): imgui_impl_*.cpp
            bindings = self.dependencies["imgui"].cpp_info.srcdirs[0]
            tc.variables["SIMPLE_LAYOUT_IMGUI_BINDINGS_DIR"] = bindings.replace("\\", "/")
        tc.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()
        if not self.conf.get("tools.build:skip_test", default=False):
            cmake.ctest(cli_args=["--output-on-failure"])

    def package(self):
        copy(self, "LICENSE", src=self.source_folder, dst=os.path.join(self.package_folder, "licenses"))
        cmake = CMake(self)
        cmake.install()

    def package_info(self):
        self.cpp_info.set_property("cmake_target_name", "sle::sle")
        self.cpp_info.libs = [self.name]

        # File dialog: shares of the network drives, folders of the user
        if self.settings.os == "Windows":
            self.cpp_info.system_libs = ["mpr", "shell32", "ole32"]

        # Sources and headers in UTF-8 (♭, ·, —…): same option as the CMake target
        if self.settings.compiler == "msvc":
            self.cpp_info.cxxflags = ["/utf-8"]
