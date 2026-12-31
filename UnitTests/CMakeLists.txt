# MIT License
#
# Copyright (c) 2018-2025 Jakub Melka and Contributors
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

function(add_familypdf_qt_test target source)
    add_executable(${target} ${source})
    target_link_libraries(${target} PRIVATE Pdf4QtLibCore Qt6::Core Qt6::Gui Qt6::Test)
    set_target_properties(${target} PROPERTIES
        WIN32_EXECUTABLE OFF
        MACOSX_BUNDLE OFF
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${PDF4QT_INSTALL_LIB_DIR}
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${PDF4QT_INSTALL_BIN_DIR}
    )
    add_test(${target} "${CMAKE_BINARY_DIR}/${PDF4QT_INSTALL_BIN_DIR}/${target}" ${ARGN})
    set_property(GLOBAL APPEND PROPERTY FAMILYPDF_TEST_TARGETS ${target})
endfunction()

add_familypdf_qt_test(UnitTests tst_lexicalanalyzertest.cpp)
add_familypdf_qt_test(UnitTestsImageOptimizer tst_imageoptimizertest.cpp)
add_familypdf_qt_test(UnitTestsFontEncoding tst_fontencodingtest.cpp)
add_familypdf_qt_test(UnitTestsSecurity tst_securityhandlertest.cpp)

add_familypdf_qt_test(UnitTestsBookmarks tst_bookmarkmanagertest.cpp)
target_link_libraries(UnitTestsBookmarks PRIVATE Pdf4QtLibGui Qt6::Widgets)
set_tests_properties(UnitTestsBookmarks PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

if(TARGET Qt6::QOffscreenIntegrationPlugin)
    add_custom_command(TARGET UnitTestsBookmarks POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:UnitTestsBookmarks>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
            "$<TARGET_FILE_DIR:UnitTestsBookmarks>/platforms/"
        VERBATIM)
endif()

add_familypdf_qt_test(UnitTestsForms tst_formbuildertest.cpp)
add_familypdf_qt_test(UnitTestsDocumentEdit tst_documentedittest.cpp)
add_familypdf_qt_test(UnitTestsMergePdfs tst_mergepdfstest.cpp)
add_familypdf_qt_test(UnitTestsInsertPages tst_insertpagestest.cpp)

if(NOT PDF4QT_BUILD_ONLY_CORE_LIBRARY)
    add_familypdf_qt_test(UnitTestsPrintExport tst_printexporttest.cpp)
    target_link_libraries(UnitTestsPrintExport PRIVATE Pdf4QtLibGui Pdf4QtLibWidgets Qt6::Widgets Qt6::PrintSupport)
    set_tests_properties(UnitTestsPrintExport PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        add_custom_command(TARGET UnitTestsPrintExport POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:UnitTestsPrintExport>/platforms"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                "$<TARGET_FILE_DIR:UnitTestsPrintExport>/platforms/"
            VERBATIM)
    endif()
endif()

if(NOT PDF4QT_BUILD_ONLY_CORE_LIBRARY)
    add_familypdf_qt_test(UnitTestsViewer tst_viewercontextmenutest.cpp
        -o "${CMAKE_BINARY_DIR}/viewer-test.log,txt"
        -o "-,txt"
        -v2)
    target_link_libraries(UnitTestsViewer PRIVATE Pdf4QtLibGui Pdf4QtLibWidgets Qt6::Widgets Qt6::Svg Qt6::PrintSupport)
    target_compile_definitions(UnitTestsViewer PRIVATE
        EDITOR_PLUGIN_PATH="$<TARGET_FILE:EditorPlugin>"
        SIGNATURE_PLUGIN_PATH="$<TARGET_FILE:SignaturePlugin>"
        SOFTPROOFING_PLUGIN_PATH="$<TARGET_FILE:SoftProofingPlugin>")
    add_dependencies(UnitTestsViewer EditorPlugin SignaturePlugin SoftProofingPlugin release_translations)
    add_custom_command(TARGET UnitTestsViewer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:UnitTestsViewer>/translations"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_BINARY_DIR}/${PDF4QT_INSTALL_TRANS_DIR}"
            "$<TARGET_FILE_DIR:UnitTestsViewer>/translations"
        VERBATIM)
    set_tests_properties(UnitTestsViewer PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
endif()

add_familypdf_qt_test(UnitTestsContentEditor tst_contenteditortest.cpp)

# Selected PDF4QT upstream regressions; retain FamilyPDF's existing suites.
add_familypdf_qt_test(UnitTestsBlendImage tst_blendimagetest.cpp)
set_tests_properties(UnitTestsBlendImage PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)

if(NOT PDF4QT_BUILD_ONLY_CORE_LIBRARY)
    add_familypdf_qt_test(UnitTestsDrawSpace tst_drawspacetest.cpp)
    target_link_libraries(UnitTestsDrawSpace PRIVATE Pdf4QtLibWidgets Qt6::Widgets)
    set_tests_properties(UnitTestsDrawSpace PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)

    # PdfTool is an executable, so its outline json converter is compiled into the test.
    add_familypdf_qt_test(UnitTestsOutline tst_outlinetest.cpp)
    target_sources(UnitTestsOutline PRIVATE
        ../PdfTool/pdfoutlinejson.cpp
        ../PdfTool/pdfoutlinejson.h)
    target_include_directories(UnitTestsOutline PRIVATE ../PdfTool)
    target_link_libraries(UnitTestsOutline PRIVATE Pdf4QtLibWidgets Qt6::Widgets)
    target_compile_definitions(UnitTestsOutline PRIVATE PDFTOOL_PATH="$<TARGET_FILE:PdfTool>")
    add_dependencies(UnitTestsOutline PdfTool)
    set_tests_properties(UnitTestsOutline PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)

    add_familypdf_qt_test(UnitTestsImageOptimizerDialog tst_imageoptimizerdialogtest.cpp)
    # This internal dialog is not exported by the Windows GUI DLL.
    target_sources(UnitTestsImageOptimizerDialog PRIVATE
        ../Pdf4QtLibGui/pdfoptimizeimagesdialog.cpp
        ../Pdf4QtLibGui/pdfoptimizeimagesdialog.h
        ../Pdf4QtLibGui/pdfoptimizeimagesdialog.ui)
    target_include_directories(UnitTestsImageOptimizerDialog PRIVATE ../Pdf4QtLibGui)
    target_link_libraries(UnitTestsImageOptimizerDialog PRIVATE Pdf4QtLibWidgets Qt6::Widgets Qt6::PrintSupport Qt6::Concurrent)
    set_tests_properties(UnitTestsImageOptimizerDialog PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 120)
endif()

get_property(FAMILYPDF_TEST_TARGETS GLOBAL PROPERTY FAMILYPDF_TEST_TARGETS)
add_custom_target(FamilyPDFValidationTests)
add_dependencies(FamilyPDFValidationTests ${FAMILYPDF_TEST_TARGETS})
