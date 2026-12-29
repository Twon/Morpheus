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
    NAME MorpheusCoreSerialisationSexpFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/serialisation_sexp_reader"
    DICT "${CMAKE_CURRENT_SOURCE_DIR}/dicts/sexp.dict"
)
target_sources(MorpheusCoreSerialisationSexpFuzz
    PRIVATE
        serialisation_sexp_reader.fuzz.cpp
)
target_link_libraries(MorpheusCoreSerialisationSexpFuzz
    PRIVATE
        morpheus::core
)

morpheus_add_fuzz_test(
    NAME MorpheusCoreSerialisationXmlFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/serialisation_xml_reader"
    DICT "${CMAKE_CURRENT_SOURCE_DIR}/dicts/xml.dict"
)
target_sources(MorpheusCoreSerialisationXmlFuzz
    PRIVATE
        serialisation_xml_reader.fuzz.cpp
)
target_link_libraries(MorpheusCoreSerialisationXmlFuzz
    PRIVATE
        morpheus::core
)

morpheus_add_fuzz_test(
    NAME MorpheusCoreSerialisationYamlFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/serialisation_yaml_reader"
    DICT "${CMAKE_CURRENT_SOURCE_DIR}/dicts/yaml.dict"
)
target_sources(MorpheusCoreSerialisationYamlFuzz
    PRIVATE
        serialisation_yaml_reader.fuzz.cpp
)
target_link_libraries(MorpheusCoreSerialisationYamlFuzz
    PRIVATE
        morpheus::core
)

morpheus_add_fuzz_test(
    NAME MorpheusCoreSerialisationMsgPackFuzz
    FOLDER "Libraries/Core/Fuzz"
    CORPUS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/corpus/serialisation_msgpack_reader"
)
target_sources(MorpheusCoreSerialisationMsgPackFuzz
    PRIVATE
        serialisation_msgpack_reader.fuzz.cpp
)
target_link_libraries(MorpheusCoreSerialisationMsgPackFuzz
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
