#pragma once

/*! \defgroup Compiler Morpheus Supported Compilers
        The compiler group of macros allow for compile time detection of the current compiler
        and version.
    @{
*/
// NOLINTBEGIN(cppcoreguidelines-macro-usage)
// clang-format off
#if !defined(MORPHEUS_COMPILER)

    /*! \def MORPHEUS_CLANG_COMPILER
            This token is used to signify the use of the Clang compiler.
     */
    #define MORPHEUS_CLANG_COMPILER                               1

    /*! \def MORPHEUS_APPLE_CLANG_COMPILER
            This token is used to signify the use of the Apple-Clang compiler.
     */
    #define MORPHEUS_APPLE_CLANG_COMPILER                         2

    /*! \def MORPHEUS_GNUC_COMPILER
            This token is used to signify the use of the GNUC C++ compiler.
     */
    #define MORPHEUS_GNUC_COMPILER                                3

    /*! \def MORPHEUS_ICC_COMPILER
            This token is used to signify the use of the Intel C++ Compiler Classic.
     */
    #define MORPHEUS_ICC_COMPILER                                 4

    /*! \def MORPHEUS_ICL_COMPILER
            This token is used to signify the use of the Intel LLVM-based C++ compiler (icx/icpx).
     */
    #define MORPHEUS_ICL_COMPILER                                 5

    /*! \def MORPHEUS_INTEL_DPC_COMPILER
            This token is used to signify the use of the Intel Data Parallel C++ compiler.
     */
    #define MORPHEUS_INTEL_DPC_COMPILER                           6

    /*! \def MORPHEUS_VISUALSTUDIO_COMPILER
            This token is used to signify the use of the Microsoft's C++ compiler. Only version
            including and beyond Visual Studio 2017 are supported.
     */
    #define MORPHEUS_VISUALSTUDIO_COMPILER                        7

    /*! \def MORPHEUS_FTLC_COMPILER
            This token is used to signify the use of the FTLC C++ compiler.
     */
    #define MORPHEUS_FTLC_COMPILER                                8

    /*! \def MORPHEUS_UNKNOWN_COMPILER
            This token is used to signify the use of the current compiler is unknown and as
            such is not supported.
     */
    #define MORPHEUS_UNKNOWN_COMPILER                             9

    /*! \def MORPHEUS_COMPILER_VERSION_NUMBER
            This is a macro which can be used to generate a compiler number composed of the
            major, minor and patch number of the compiler.
     */
    #define MORPHEUS_COMPILER_VERSION_NUMBER(major, minor, patch) (((major)*10000000) + ((minor)*100000) + (patch))

    /*! \def    MORPHEUS_COMPILER
            This token is used project wide to detect the current compiler being used to build
            the code base.

        \def    MORPHEUS_COMP_VER
            This token is used to numerate the version of the current compiler
            (denoted by MORPHEUS_COMPILER)
     */
    #if defined(__FTLC__)

        #define MORPHEUS_COMPILER MORPHEUS_FTLC_COMPILER
        #define MORPHEUS_COMP_VER                                                                                      \
            MORPHEUS_COMPILER_VERSION_NUMBER(__FTLC_MAJOR__, __FTLC_MINOR__, __FTLC_PATCHLEVEL__)
        #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
        #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0

    #elif defined(__INTEL_COMPILER)

        #define MORPHEUS_COMPILER MORPHEUS_ICC_COMPILER
        #if defined(__ICL)
            #define MORPHEUS_COMP_VER __ICL
        #else
            #define MORPHEUS_COMP_VER __INTEL_COMPILER
        #endif

        #if defined(_MSC_VER)
            #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 1
            #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0
        #else
            #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
            #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   1
        #endif

    #elif defined(__INTEL_LLVM_COMPILER)

        #if defined(SYCL_LANGUAGE_VERSION)
            #define MORPHEUS_COMPILER MORPHEUS_INTEL_DPC_COMPILER
        #else
            #define MORPHEUS_COMPILER MORPHEUS_ICL_COMPILER
        #endif
        #define MORPHEUS_COMP_VER __INTEL_LLVM_COMPILER

        #if defined(_MSC_VER)
            #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 1
            #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0
        #else
            #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
            #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   1
        #endif

    #elif defined(__clang__)

        #if defined(__apple_build_version__)
            #define MORPHEUS_COMPILER MORPHEUS_APPLE_CLANG_COMPILER
            #define MORPHEUS_COMP_VER __apple_build_version__
        #else
            #define MORPHEUS_COMPILER MORPHEUS_CLANG_COMPILER
            #define MORPHEUS_COMP_VER                                                                                      \
                MORPHEUS_COMPILER_VERSION_NUMBER(__clang_major__, __clang_minor__, __clang_patchlevel__)
        #endif // defined(__apple_build_version__)
        #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
        #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0

    #elif defined(__GNUC__)

        #define MORPHEUS_COMPILER MORPHEUS_GNUC_COMPILER
        #define MORPHEUS_COMP_VER MORPHEUS_COMPILER_VERSION_NUMBER(__GNUC__, __GNUC_MINOR__, __GNUC_PATCHLEVEL__)
        #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
        #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0

    #elif defined(_MSC_VER)

        #define MORPHEUS_COMPILER MORPHEUS_VISUALSTUDIO_COMPILER
        #define MORPHEUS_COMP_VER _MSC_VER
        #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
        #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0

    #else

        #define MORPHEUS_COMPILER MORPHEUS_UNKNOWN_COMPILER
        #define MORPHEUS_COMP_VER 0
        #define MORPHEUS_INTEL_COMPILER_FOR_WINDOWS 0
        #define MORPHEUS_INTEL_COMPILER_FOR_LINUX   0

    #endif

    /*! \def MORPHEUS_IS_CLANG_COMPILER
            This is a macro which can be used with preprocessor directives to conditionally
            compile code paths if the current compiler is a variant of the Clang compiler.
     */
    #define MORPHEUS_IS_CLANG_COMPILER                                                                                \
        ((MORPHEUS_COMPILER == MORPHEUS_CLANG_COMPILER) || (MORPHEUS_COMPILER == MORPHEUS_APPLE_CLANG_COMPILER))

    /*! \def MORPHEUS_IS_INTEL_LLVM_COMPILER
            This is a macro which can be used with preprocessor directives to conditionally
            compile code paths if the current compiler is an Intel LLVM-based compiler (icx/icpx/dpcpp).
     */
    #define MORPHEUS_IS_INTEL_LLVM_COMPILER                                                                           \
        ((MORPHEUS_COMPILER == MORPHEUS_ICL_COMPILER) || (MORPHEUS_COMPILER == MORPHEUS_INTEL_DPC_COMPILER))

    /*! \def MORPHEUS_IS_INTEL_COMPILER
            This is a macro which can be used with preprocessor directives to conditionally
            compile code paths if the current compiler is any variant of the Intel C++ compiler.
     */
    #define MORPHEUS_IS_INTEL_COMPILER                                                                                \
        ((MORPHEUS_COMPILER == MORPHEUS_ICC_COMPILER) || MORPHEUS_IS_INTEL_LLVM_COMPILER)

    /*! \def MORPHEUS_IS_GCC_COMPATIBLE_COMPILER
            This is a macro which can be used with preprocessor directives to conditionally
            compile code paths if the current compiler is compatible with the settings of the
            GCC compiler.
     */
    #define MORPHEUS_IS_GCC_COMPATIBLE_COMPILER                                                                        \
        ((MORPHEUS_COMPILER == MORPHEUS_GNUC_COMPILER) || (MORPHEUS_COMPILER == MORPHEUS_FTLC_COMPILER) ||             \
            MORPHEUS_IS_CLANG_COMPILER || (MORPHEUS_INTEL_COMPILER_FOR_LINUX))

    /*! \def MORPHEUS_IS_VISUALSTUDIO_COMPATIBLE_COMPILER
            This is a macro which can be used with preprocessor directives to conditionally
            compile code paths if the current compiler is compatible with the settings of the
            Visual Studio compiler.
     */
    #define MORPHEUS_IS_VISUALSTUDIO_COMPATIBLE_COMPILER                                                               \
        ((MORPHEUS_COMPILER == MORPHEUS_VISUALSTUDIO_COMPILER) || (MORPHEUS_INTEL_COMPILER_FOR_WINDOWS))

#endif // !defined ( MORPHEUS_COMPILER )
// clang-format on
// NOLINTEND(cppcoreguidelines-macro-usage)
/// @}
