add_executable(qrcodeprovider_test qrcodeprovider_test.cpp)
target_include_directories(qrcodeprovider_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/qt-qrcode/lib
)
target_link_libraries(qrcodeprovider_test PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test ${QRENCODE_LIBRARY}
)
add_test(NAME qrcodeprovider_test COMMAND qrcodeprovider_test)

add_executable(qml_smoke_test qml_smoke_test.cpp ../IPS4MCO/qml.qrc)
target_include_directories(qml_smoke_test PRIVATE ../include ../qt-qrcode/lib)
target_link_libraries(qml_smoke_test PRIVATE terminal_presentation terminal_adapters Qt6::QuickTest Qt6::QuickControls2 ${QRENCODE_LIBRARY})
add_test(NAME qml_smoke_test COMMAND qml_smoke_test -input ${CMAKE_CURRENT_SOURCE_DIR})
set_tests_properties(qml_smoke_test PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Material"
    TIMEOUT 30
)

add_executable(terminal_core_test terminal_core_test.cpp)
target_link_libraries(terminal_core_test PRIVATE terminal_presentation terminal_adapters Qt6::Test)
add_test(NAME terminal_core_test COMMAND terminal_core_test)
set_tests_properties(terminal_core_test PROPERTIES TIMEOUT 60)

add_executable(recovery_test recovery_test.cpp)
target_link_libraries(recovery_test PRIVATE terminal_adapters Qt6::Test)
add_test(NAME recovery_test COMMAND recovery_test)
set_tests_properties(recovery_test PROPERTIES TIMEOUT 30)

add_executable(sync_test sync_test.cpp)
target_link_libraries(sync_test PRIVATE terminal_adapters Qt6::Test)
add_test(NAME sync_test COMMAND sync_test)
set_tests_properties(sync_test PROPERTIES TIMEOUT 60 SKIP_REGULAR_EXPRESSION "SKIP +:")
