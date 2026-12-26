#include "morpheus/core/serialisation/exceptions.hpp"

#include <catch2/catch_all.hpp>

#if (MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER)
    #pragma warning(push)
    // unreachable code
    #pragma warning(disable : 4702)
#endif // (MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER)

using namespace Catch;

namespace morpheus::serialisation
{

TEST_CASE("Serialisatoin exception helpers", "[morpheus.serialisation.exception.helpers]")
{
    REQUIRE_THROWS_AS(throwBinaryException("Test binary exception"), BinaryException);
    REQUIRE_THROWS_AS(throwJsonException("Tesst Json exception"), JsonException);
    REQUIRE_THROWS_AS(throwMsgPackException("Test msgpack exception"), MsgPackException);
    REQUIRE_THROWS_AS(throwTextException("Test text exception"), TextException);
    REQUIRE_THROWS_AS(throwSexpException("Test sexp exception"), SexpException);
    REQUIRE_THROWS_AS(throwXmlException("Test XML exception"), XmlException);
    REQUIRE_THROWS_AS(throwYamlException("Test YAML exception"), YamlException);
}

} // namespace morpheus::serialisation

#if (MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER)
    #pragma warning(pop)
#endif // (MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER)
