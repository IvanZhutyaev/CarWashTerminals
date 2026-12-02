add_executable(qrcodeprovider_test qrcodeprovider_test.cpp)
target_include_directories(qrcodeprovider_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/qt-qrcode/lib
)
target_link_libraries(qrcodeprovider_test PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test ${QRENCODE_LIBRARY}
)
add_test(NAME qrcodeprovider_test COMMAND qrcodeprovider_test)
