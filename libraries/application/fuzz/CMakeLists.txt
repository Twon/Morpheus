morpheus_add_fuzz_test(
    NAME MorpheusApplicationVersionFuzz
    FOLDER "Libraries/Application/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/version_scan"
)
target_sources(MorpheusApplicationVersionFuzz
    PRIVATE
        version_scan.fuzz.cpp
)
target_link_libraries(MorpheusApplicationVersionFuzz
    PRIVATE
        morpheus::application
)

morpheus_add_fuzz_test(
    NAME MorpheusApplicationPoFuzz
    FOLDER "Libraries/Application/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/po_options"
)
target_sources(MorpheusApplicationPoFuzz
    PRIVATE
        po_options.fuzz.cpp
)
target_link_libraries(MorpheusApplicationPoFuzz
    PRIVATE
        morpheus::application
)
