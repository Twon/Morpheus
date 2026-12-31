# The MIT License (MIT)
#
# Copyright (c) 2021 Antony Peacock
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
from conan import ConanFile
from conan.errors import ConanException, ConanInvalidConfiguration
from conan.tools.build import check_min_cppstd
from conan.tools.cmake import cmake_layout, CMake, CMakeDeps, CMakeToolchain
from conan.tools.env import VirtualBuildEnv
from conan.tools.files import copy, load, rmdir
from conan.tools.scm import Version
from conan.tools.system.package_manager import Apt
import re, os.path
import subprocess
import sys

required_conan_version = ">=2.28"

def get_cmake_version():
    try:
        out, _ = subprocess.Popen(["cmake", "--version"], stdout=subprocess.PIPE, shell=False).communicate()
        out = out.decode(sys.stdout.encoding)
        version_line = out.split('\n', 1)[0]
        version_str = version_line.rsplit(' ', 1)[-1]
        return Version(version_str)
    except Exception as e:
        raise ConanException("Error retrieving CMake version: '{}'".format(e))

class Morpheus(ConanFile):
    name = "morpheus"
    homepage = "https://github.com/Twon/Morpheus"
    description = "Cross plafrom game engine build using C++23"
    topics = ("low-latency", "game-engine", "rendering-engine")
    license = "MIT"
    url = "https://github.com/Twon/Morpheus"
    package_type = "library"
    settings = "os", "compiler", "build_type", "arch"
    no_copy_source = True
    options = {
        "build_docs": [True, False],
        "fPIC": [True, False],
        "link_with_mold": [True, False],
        "shared": [True, False],
        "tools": [True, False],
        "with_gfx": [True, False],
        "with_rs_direct_x12": [True, False],
        "with_rs_metal": [True, False],
        "with_rs_opengl": [True, False],
        "with_rs_vulkan": [True, False]
    }
    default_options = {
        "build_docs": False,
        "fPIC": True,
        "link_with_mold": True,
        "shared": False,
        "tools": True,
        "with_gfx": True,
        "with_rs_direct_x12": True,
        "with_rs_metal": True,
        "with_rs_opengl": True,
        "with_rs_vulkan": True,
     }

    def set_version(self):
        content = load(self, os.path.join(os.path.dirname(__file__), "version.txt"))
        version = re.search(r'(\d+\.\d+\.\d+)', content).group(1)
        self.version = version.strip()

    def checkMoldIsSupported(self):
        """ Mold is only tested on Linux with gcc and clang. In future support for icc may be added. """
        return self.settings.os == "Linux" and (self.settings.compiler == "clang" or self.settings.compiler == "gcc")

    @property
    def _isIntelWindowsModern(self):
        """ Intel oneAPI on Windows uses the host MSVC STL (VS 2022+). """
        return self.settings.compiler == "intel-cc" and self.settings.os == "Windows" and Version(self.settings.compiler.version) >= Version("2024.0")

    @property
    def _isFtlc(self):
        """ Whether the active compiler is FTLC.

        Conan's SettingsItem.__eq__ validates the right-hand side against the active settings.yml,
        which raises ConanException for custom compilers like 'ftlc' when .conan/settings_user.yml
        is not installed (e.g. on GCC/Clang/MSVC environments). Comparing via str() avoids that
        validation and safely returns False on non-FTLC profiles.
        """
        return str(self.settings.compiler) == "ftlc"

    @property
    def useDate(self):
        """ Does the current compiler version lack support for Date and timezones via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        std_support = (compiler == "msvc" and version >= 193) or (compiler == "gcc" and version >= Version("14")) or \
                      self._isIntelWindowsModern or (self._isFtlc and version >= Version("0.5"))
        return not std_support

    @property
    def useExpected(self):
        """ Does the current compiler version lack support for std::expected via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        std_support = (compiler == "msvc" and version >= 193) or (compiler == "gcc" and version >= Version("13")) or \
                      (compiler == "clang" and version >= Version("17")) or (compiler == "apple-clang" and version >= Version("15")) or \
                      self._isIntelWindowsModern or (self._isFtlc and version >= Version("0.5"))
        return not std_support

    @property
    def useFMT(self):
        """ Does the current compiler version lack support for std::format or std::print via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        std_support = (compiler == "msvc" and version >= 193) or (compiler == "gcc" and version >= Version("14")) or \
                      (compiler == "clang" and version >= Version("19")) or self._isIntelWindowsModern or \
                      (self._isFtlc and version >= Version("0.5"))
        return not std_support

    @property
    def useMDSpan(self):
        """ Does the current compiler version lack support for std::mdspan via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        update = compiler.get_safe("update")
        msvc_support = compiler == "msvc" and (version > Version("193") or (version == Version("193") and update is not None and Version(str(update)) >= Version("9")))
        std_support = msvc_support or (compiler == "gcc" and version >= Version("16")) or \
                      (compiler == "clang" and version >= Version("18")) or (compiler == "apple-clang" and version >= Version("15")) or \
                      (self._isFtlc and version >= Version("0.5"))
        return not std_support

    @property
    def useRanges(self):
        """ Does the current compiler version lack support for std::ranges via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        std_support = (compiler == "msvc" and version >= 193) or (compiler == "gcc" and version >= Version("10")) or \
                      (compiler == "clang" and version >= Version("16")) or (compiler == "apple-clang" and version >= Version("15")) or \
                      self._isIntelWindowsModern or (self._isFtlc and version >= Version("0.5"))
        return not std_support

    @property
    def useOutPtr(self):
        """ Does the current compiler version lack support for std::out_ptr via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        std_support = (compiler == "msvc" and version >= 193) or (compiler == "gcc" and version >= Version("14")) or \
                      (compiler == "clang" and version >= Version("19")) or self._isIntelWindowsModern or \
                      (self._isFtlc and version >= Version("0.5"))
        return not std_support

    @property
    def useValueTypes(self):
        """ Does the current compiler version lack support for std::indirect and std::polymorphic via the STL. """
        compiler = self.settings.compiler
        version = Version(self.settings.compiler.version)
        std_support = (compiler == "gcc" and version >= Version("16.1"))
        return not std_support

    def config_options(self):
        if not self.checkMoldIsSupported():
            self.options.rm_safe("link_with_mold")

        if self._isFtlc:
            # FTLC produces static executables and cannot link prebuilt system graphics libraries.
            self.options.with_gfx = False
            self.options.rm_safe("with_rs_direct_x12")
            self.options.rm_safe("with_rs_metal")
            self.options.rm_safe("with_rs_opengl")
            self.options.rm_safe("with_rs_vulkan")

        if not (self.settings.os in ["Macos", "iOS", "tvOS"]):
            self.options.rm_safe("with_rs_metal")

        if not (self.settings.os in ["Windows"]):
            self.options.rm_safe("with_rs_direct_x12")

        # Upstream glbinding/3.5.0 uses CMake's WriteCompilerDetectionHeader without IntelLLVM support,
        # causing glbinding_features.h to fail compilation with #error Unsupported compiler.
        if self.settings.compiler == "intel-cc":
            self.options.rm_safe("with_rs_opengl")

    def build_requirements(self):
        self.tool_requires("ninja/1.13.2")
        if not self.conf.get("tools.build:skip_test", default=False, check_type=bool):
            self.test_requires("catch2/3.16.0")
            self.test_requires("gtest/1.18.0")
            if self.options.get_safe("with_gfx", False):
                self.test_requires("sdl/3.4.16")

        if get_cmake_version() < Version("4.4.2"):
            self.tool_requires("cmake/4.4.2")

        if self.options.build_docs:
            self.build_requires("doxygen/1.17.0")

        if self.options.get_safe("link_with_mold", False):
            self.build_requires("mold/2.42.0")

    def requirements(self):
        self.requires("boost/1.93.0", transitive_headers=True, transitive_libs=True)
        self.requires("ctre/3.10.0", transitive_headers=True)
        if self.options.get_safe("with_gfx", False):
            self.requires("ftxui/7.0.3")
        self.requires("libassert/2.2.1", transitive_headers=True, transitive_libs=True)
        self.requires("magic_enum/0.9.7", transitive_headers=True)
        self.requires("ms-gsl/4.2.0", transitive_headers=True)
        self.requires("rapidjson/cci.20250205", transitive_headers=True)
        self.requires("scnlib/4.0.1", transitive_headers=True, transitive_libs=True)
        self.requires("unordered_dense/4.8.1", transitive_headers=True)

        if self.options.get_safe("with_rs_vulkan", False):
            self.requires("vulkan-headers/1.4.357.0", transitive_headers=True)

            if self.settings.os in ["Macos", "iOS", "tvOS"]:
                self.requires("moltenvk/1.4.2", transitive_headers=True)

        if self.options.get_safe("with_rs_opengl", False):
            self.requires("glbinding/3.5.0", transitive_headers=True, transitive_libs=True)
            self.requires("khrplatform/cci.20200529", transitive_headers=True)

        if self.settings.os in ["Windows"]:
            self.requires("wil/1.0.250325.1", transitive_headers=True)

        if self.useDate:
            self.requires("date/3.0.4", transitive_headers=True, transitive_libs=True)

        if self.useExpected:
            self.requires("tl-expected/20190710", transitive_headers=True)

        if self.useFMT:
            self.requires("fmt/12.1.0", transitive_headers=True, transitive_libs=True)

        if self.useMDSpan:
            self.requires("mdspan/0.6.0", transitive_headers=True)

        if self.useRanges:
            self.requires("range-v3/0.12.0", transitive_headers=True)

        if self.useOutPtr:
            self.requires("out_ptr/cci.20211119", transitive_headers=True)

        if self.useValueTypes:
            self.requires("value_types/1.0.0", transitive_headers=True)

    def system_requirements(self):
        if self.settings.os == "Linux":
            apt = Apt(self)
            if self.options.get_safe("with_gfx", False):
                apt.install(["libx11-dev", "libxrandr-dev"], update=True, check=True)
            apt.install(["tzdata"], update=True, check=True)

            if self.options.get_safe("with_rs_opengl", False):
                apt.install(["libgl-dev", "libopengl-dev", "libglu1-mesa-dev", "libgles2-mesa-dev"], update=True, check=True)

    @property
    def _minimum_cpp_standard(self):
        return 20

    @property
    def _minimum_compilers_version(self):
        return {
            "intel-cc": "2024.0",
            "msvc": "16",
            "gcc": "12",
            "clang": "13",
            "apple-clang": "13",
            "ftlc": "0.5"
        }

    def configure(self):
        # Only build the Boost compiled libraries Morpheus links (log, test, program_options,
        # filesystem), their transitive dependencies (atomic, chrono, container, date_time,
        # exception, regex, thread), and serialization (built implicitly by Boost 1.91.0 b2
        # even when --without-serialization is passed, which triggers a Conan package_info()
        # error if without_serialization=True). All Boost headers remain available via Boost::headers.
        unused_boost_libs = (
            "charconv",
            "cobalt",
            "context",
            "contract",
            "coroutine",
            "fiber",
            "graph",
            "graph_parallel",
            "iostreams",
            "json",
            "locale",
            "math",
            "mpi",
            "nowide",
            "process",
            "python",
            "random",
            "stacktrace",
            "timer",
            "type_erasure",
            "url",
            "wave",
        )
        for lib in unused_boost_libs:
            setattr(self.options["boost"], f"without_{lib}", True)
        if self.settings.compiler == "intel-cc" or self._isFtlc:
            # Boost.Build passes classic compiler PCH flags that icpx and ftlc do not accept.
            self.options["boost"].pch = False

        if self._isFtlc and self.options.get_safe("with_gfx", False):
            raise ConanInvalidConfiguration(
                "FTLC produces static executables and does not support building graphics libraries (with_gfx=True)."
            )

        if not self.options.get_safe("with_gfx", False):
            self.options.rm_safe("with_rs_direct_x12")
            self.options.rm_safe("with_rs_metal")
            self.options.rm_safe("with_rs_opengl")
            self.options.rm_safe("with_rs_vulkan")

        if not self.conf.get("tools.build:skip_test", default=False, check_type=bool) and self.options.get_safe("with_gfx", False):
            self.options["sdl"].audio = False
            self.options["sdl"].camera = False
            self.options["sdl"].dialog = False
            self.options["sdl"].gpu = False
            self.options["sdl"].haptic = False
            self.options["sdl"].hidapi = False
            self.options["sdl"].joystick = False
            self.options["sdl"].opengl = False
            self.options["sdl"].opengles = False
            self.options["sdl"].power = False
            self.options["sdl"].render = False
            self.options["sdl"].sensor = False
            self.options["sdl"].tray = False
            self.options["sdl"].vulkan = False
            if self.settings.os == "Linux":
                # Morpheus Linux windowing targets X11; disable Wayland/DBus/udev to avoid extra system/Conan dependencies.
                self.options["sdl"].dbus = False
                self.options["sdl"].libudev = False
                self.options["sdl"].wayland = False

        if self.settings.compiler.get_safe("cppstd"):
            check_min_cppstd(self, self._minimum_cpp_standard)
        min_version = self._minimum_compilers_version.get(
            str(self.settings.compiler))
        if not min_version:
            self.output.warn("{} recipe lacks information about the {} "
                             "compiler support.".format(
                                 self.name, self.settings.compiler))
        else:
            if Version(self.settings.compiler.version) < min_version:
                raise ConanInvalidConfiguration(
                    "{} requires C++{} support. "
                    "The current compiler {} {} does not support it.".format(
                        self.name, self._minimum_cpp_standard,
                        self.settings.compiler,
                        self.settings.compiler.version))

    def generate(self):
        tc = CMakeToolchain(self)
        tc.variables["BUILD_SHARED_LIBS"] = self.options.shared
        tc.variables["MORPHEUS_BUILD_DOCUMENTATION"] = self.options.build_docs
        tc.variables["MORPHEUS_BUILD_GFX"] = self.options.get_safe("with_gfx", False)
        tc.variables["MORPHEUS_LINK_WITH_MOLD"] = self.options.get_safe("link_with_mold", False)
        tc.variables["MORPHEUS_RENDER_SYSTEM_DIRECT_X12"] = self.options.get_safe("with_rs_direct_x12", False)
        tc.variables["MORPHEUS_RENDER_SYSTEM_METAL"] = self.options.get_safe("with_rs_metal", False)
        tc.variables["MORPHEUS_RENDER_SYSTEM_OPENGL4"] = self.options.get_safe("with_rs_opengl", False)
        tc.variables["MORPHEUS_RENDER_SYSTEM_VULKAN"] = self.options.get_safe("with_rs_vulkan", False)
        tc.generate()
        deps = CMakeDeps(self)
        deps.generate()
        ms = VirtualBuildEnv(self)
        ms.generate()

    def layout(self):
        cmake_layout(self)
        if os.environ.get("VisualStudioVersion"):
            self.folders.generators = "generators"

    def export_sources(self):
        copy(self, "CMakeLists.txt", src=self.recipe_folder, dst=self.export_sources_folder)
        copy(self, "LICENSE", src=self.recipe_folder, dst=self.export_sources_folder)
        copy(self, "version.txt", src=self.recipe_folder, dst=self.export_sources_folder)
        copy(self, "cmake/*", src=self.recipe_folder, dst=self.export_sources_folder)
        copy(self, "examples/*", src=self.recipe_folder, dst=self.export_sources_folder)
        copy(self, "libraries/*", src=self.recipe_folder, dst=self.export_sources_folder)

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        copy(self, pattern="LICENSE", src=self.source_folder, dst=os.path.join(self.package_folder, "licenses"))
        cmake = CMake(self)
        cmake.install()
        rmdir(self, os.path.join(self.package_folder, "lib", "cmake"))

    def package_info(self):
        self.cpp_info.set_property("cmake_file_name", "Morpheus")
        self.cpp_info.set_property("cmake_target_name", "morpheus::morpheus")

        # Core library
        core = self.cpp_info.components["core"]
        core.set_property("cmake_target_name", "morpheus::core")
        core.libs = ["MorpheusCore"]
        core.requires = [
            "boost::headers",
            "boost::log",
            "boost::unit_test_framework",
            "ctre::ctre",
            "libassert::libassert",
            "magic_enum::magic_enum",
            "ms-gsl::ms-gsl",
            "rapidjson::rapidjson",
            "scnlib::scnlib",
            "unordered_dense::unordered_dense",
        ]

        if self.settings.os == "Windows":
            core.defines.append("BOOST_USE_WINAPI_VERSION=BOOST_WINAPI_NTDDI_WIN10")
            core.requires.append("wil::wil")
        elif self.settings.os == "Macos":
            core.defines.append("_GNU_SOURCE=1")
        elif self.settings.os == "Linux" and not self._isFtlc:
            core.system_libs.append("dl")

        if self.settings.compiler == "msvc":
            core.cxxflags.extend(["/Zc:__cplusplus", "/Zc:preprocessor"])
        elif self.settings.compiler == "gcc" and Version(self.settings.compiler.version) >= Version("14"):
            core.system_libs.append("stdc++exp")

        if self.useDate:
            core.requires.append("date::date")

        if self.useExpected:
            core.requires.append("tl-expected::tl-expected")

        if self.useFMT:
            core.requires.append("fmt::fmt")

        if self.useMDSpan:
            core.requires.append("mdspan::mdspan")

        if self.useRanges:
            core.requires.append("range-v3::range-v3")

        if self.useOutPtr:
            core.requires.append("out_ptr::out_ptr")

        if self.useValueTypes:
            core.requires.append("value_types::value_types")

        # Application library
        application = self.cpp_info.components["application"]
        application.set_property("cmake_target_name", "morpheus::application")
        application.libs = ["MorpheusApplication"]
        application.requires = ["core", "boost::program_options"]

        if self.options.get_safe("with_gfx", False):
            # Graphics platform library
            gfx_platform = self.cpp_info.components["gfx_platform"]
            gfx_platform.set_property("cmake_target_name", "morpheus::gfx::platform")
            gfx_platform.libs = ["MorpheusGfxPlatform"]
            gfx_platform.requires = ["application", "core"]
            if self.settings.os == "Macos":
                gfx_platform.frameworks.extend(["Foundation", "Cocoa", "QuartzCore"])
            elif self.settings.os == "Linux":
                gfx_platform.system_libs.extend(["X11", "Xrandr"])

            # Visualisation library
            vis = self.cpp_info.components["vis"]
            vis.set_property("cmake_target_name", "morpheus::vis")
            vis.libs = ["MorpheusVisualisation"]
            vis.requires = ["application", "core", "gfx_platform", "ftxui::ftxui"]

            if self.options.get_safe("with_rs_direct_x12", False):
                d3d12 = self.cpp_info.components["gfx_d3d12"]
                d3d12.set_property("cmake_target_name", "morpheus::gfx::d3d12")
                d3d12.libs = ["MorpheusGfxD3D12"]
                d3d12.requires = ["gfx_platform"]
                d3d12.system_libs = ["d3d12", "dxgi"]
                vis.requires.append("gfx_d3d12")
                vis.defines.append("MORPHEUS_RENDER_SYSTEM_DIRECT_X12=1")

            if self.options.get_safe("with_rs_metal", False):
                metal = self.cpp_info.components["gfx_metal"]
                metal.set_property("cmake_target_name", "morpheus::gfx::metal")
                metal.libs = ["MorpheusGfxMetal"]
                metal.requires = ["gfx_platform"]
                metal.frameworks = ["Metal", "QuartzCore"]
                vis.requires.append("gfx_metal")
                vis.defines.append("MORPHEUS_RENDER_SYSTEM_METAL=1")

            if self.options.get_safe("with_rs_opengl", False):
                gl4 = self.cpp_info.components["gfx_gl4"]
                gl4.set_property("cmake_target_name", "morpheus::gfx::gl4")
                gl4.libs = ["MorpheusGfxGL4"]
                gl4.requires = ["gfx_platform", "glbinding::glbinding", "khrplatform::khrplatform"]
                if self.settings.os == "Windows":
                    gl4.requires.append("boost::filesystem")
                    gl4.system_libs.append("opengl32")
                elif self.settings.os == "Macos":
                    gl4.frameworks.append("OpenGL")
                elif self.settings.os == "Linux":
                    gl4.system_libs.append("GL")
                vis.requires.append("gfx_gl4")
                vis.defines.append("MORPHEUS_RENDER_SYSTEM_OPENGL4=1")

            if self.options.get_safe("with_rs_vulkan", False):
                vulkan = self.cpp_info.components["gfx_vulkan"]
                vulkan.set_property("cmake_target_name", "morpheus::gfx::vulkan")
                vulkan.libs = ["MorpheusGfxVulkan"]
                vulkan.defines = ["VK_NO_PROTOTYPES", "VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1"]
                vulkan.requires = ["gfx_platform", "vulkan-headers::vulkanheaders"]
                if self.settings.os in ["Macos", "iOS", "tvOS"]:
                    vulkan.requires.append("moltenvk::moltenvk")
                vis.requires.append("gfx_vulkan")
                vis.defines.append("MORPHEUS_RENDER_SYSTEM_VULKAN=1")

            if self.settings.os == "Windows":
                gfx_intel = self.cpp_info.components["gfx_intel"]
                gfx_intel.set_property("cmake_target_name", "morpheus::gfx::intel")
                gfx_intel.libs = ["MorpheusGfxIntel", "GraphicsControlLibrary"]
                gfx_intel.requires = ["gfx_platform"]

                gfx_nvidia = self.cpp_info.components["gfx_nvidia"]
                gfx_nvidia.set_property("cmake_target_name", "morpheus::gfx::nvidia")
                gfx_nvidia.libs = ["MorpheusGfxNVidia", "Nvapi"]
                gfx_nvidia.requires = ["gfx_platform", "boost::filesystem"]
