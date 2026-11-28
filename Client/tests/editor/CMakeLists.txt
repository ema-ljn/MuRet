# The world editor's tests (src/editor/), one executable per test_*.cpp. EditorTestSupport holds the fixtures they
# share (support/), included as "editor/support/...".
file(GLOB editor_support_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/support/*.cpp")
add_library(EditorTestSupport STATIC ${editor_support_sources})
target_link_libraries(EditorTestSupport PUBLIC EditorLib GameTestSupport)
mu_set_warnings(EditorTestSupport)
mu_reuse_precompiled_headers(EditorTestSupport EngineTestSupport)

mu_add_module_tests(LINK_LIBS EditorTestSupport EditorLib)
