morpheus_add_fuzz_test(
    NAME MorpheusCoreSerialisationJsonFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/serialisation_json_reader"
    DICT "${CMAKE_CURRENT_SOURCE_DIR}/dicts/json.dict"
)
target_sources(MorpheusCoreSerialisationJsonFuzz
    PRIVATE
        serialisation_json_reader.fuzz.cpp
)
target_link_libraries(MorpheusCoreSerialisationJsonFuzz
    PRIVATE
        morpheus::core
)

morpheus_add_fuzz_test(
    NAME MorpheusCoreSerialisationBinaryFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/serialisation_binary_reader"
)
target_sources(MorpheusCoreSerialisationBinaryFuzz
    PRIVATE
        serialisation_binary_reader.fuzz.cpp
)
target_link_libraries(MorpheusCoreSerialisationBinaryFuzz
    PRIVATE
        morpheus::core
)

morpheus_add_fuzz_test(
    NAME MorpheusCoreConversionChronoFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/conversion_chrono"
)
target_sources(MorpheusCoreConversionChronoFuzz
    PRIVATE
        conversion_chrono.fuzz.cpp
)
target_link_libraries(MorpheusCoreConversionChronoFuzz
    PRIVATE
        morpheus::core
)
