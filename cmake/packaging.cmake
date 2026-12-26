include_guard(GLOBAL)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR} PATTERN ".gitkeep" EXCLUDE)
install(DIRECTORY assets/ DESTINATION assets PATTERN ".gitkeep" EXCLUDE)
install(
    FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/PackageREADME.md"
    DESTINATION .
    RENAME README.md
)
install(FILES LICENSE DATA_LICENSE.txt THIRD_PARTY_NOTICES.md CHANGELOG.md DESTINATION .)
install(
    DIRECTORY docs/
    DESTINATION docs
    FILES_MATCHING
    PATTERN "*.md"
    PATTERN "*.png"
    PATTERN "plans" EXCLUDE
    PATTERN ".gitkeep" EXCLUDE
)
install(
    DIRECTORY examples/
    DESTINATION examples
    FILES_MATCHING
    PATTERN "*.md"
    PATTERN "*.cpp"
    PATTERN "CMakeLists.txt"
    PATTERN "build" EXCLUDE
    PATTERN "out" EXCLUDE
)
install(
    DIRECTORY tools/
    DESTINATION tools
    FILES_MATCHING
    PATTERN "*.py"
    PATTERN "*.md"
    PATTERN "__pycache__" EXCLUDE
    PATTERN ".pytest_cache" EXCLUDE
    PATTERN "benchmark" EXCLUDE
    PATTERN "build_release_package.py" EXCLUDE
)

set(thestars_install_targets TheStarsCore TheStarsApplication)
if(TARGET TheStarsD3D11)
    list(APPEND thestars_install_targets TheStarsD3D11)
endif()
if(TARGET TheStarsGenerator)
    list(APPEND thestars_install_targets TheStarsGenerator)
endif()

install(
    TARGETS ${thestars_install_targets}
    EXPORT TheStarsTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

if(TARGET TheStarsGenerate)
    install(TARGETS TheStarsGenerate RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(TARGET TheStarsBenchmark)
    install(TARGETS TheStarsBenchmark RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

configure_package_config_file(
    cmake/TheStarsConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/TheStarsConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/TheStars
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/TheStarsConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(
    EXPORT TheStarsTargets
    NAMESPACE TheStars::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/TheStars
)
install(
    FILES
        "${CMAKE_CURRENT_BINARY_DIR}/TheStarsConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/TheStarsConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/TheStars
)
