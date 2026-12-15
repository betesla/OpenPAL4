cmake_minimum_required(VERSION 3.24)
project(Pal4SourceFontMetrics LANGUAGES C CXX)
include(FetchContent)
# Development resource conversion only. Never link this historical rasterizer
# into the game or the RmlUi runtime. Keep its symbols in this standalone tool.
FetchContent_Declare(pal4_metrics_freetype
    URL https://codeload.github.com/freetype/freetype/zip/refs/tags/VER-2-3-1
    URL_HASH SHA256=0464e7086819730eb618c04fda2de496b542f5a2a488ae146afe5829f1b7eb82)
FetchContent_GetProperties(pal4_metrics_freetype)
if(NOT pal4_metrics_freetype_POPULATED)
    FetchContent_Populate(pal4_metrics_freetype)
endif()
set(font_source "${pal4_metrics_freetype_SOURCE_DIR}")
set(font_modules autofit/autofit bdf/bdf cff/cff cid/type1cid pcf/pcf
    pfr/pfr psaux/psaux pshinter/pshinter psnames/psnames raster/raster
    sfnt/sfnt smooth/smooth truetype/truetype type1/type1 type42/type42
    winfonts/winfnt gzip/ftgzip lzw/ftlzw base/ftbase base/ftinit
    base/ftsystem base/ftdebug base/ftglyph base/ftbitmap)
add_library(pal4_metrics_freetype STATIC)
foreach(module IN LISTS font_modules)
    target_sources(pal4_metrics_freetype PRIVATE "${font_source}/src/${module}.c")
endforeach()
target_compile_definitions(pal4_metrics_freetype PRIVATE FT2_BUILD_LIBRARY)
target_include_directories(pal4_metrics_freetype SYSTEM PUBLIC "${font_source}/include")
add_executable(pal4-rmlui-font-metrics export_metrics.cpp)
target_compile_features(pal4-rmlui-font-metrics PRIVATE cxx_std_17)
target_link_libraries(pal4-rmlui-font-metrics PRIVATE pal4_metrics_freetype)
if(MSVC)
    target_compile_options(pal4-rmlui-font-metrics PRIVATE /utf-8 /W4)
endif()
