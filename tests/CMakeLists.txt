add_executable(qrcodeprovider_test qrcodeprovider_test.cpp)
target_include_directories(qrcodeprovider_test PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/qt-qrcode/lib
)
target_link_libraries(qrcodeprovider_test PRIVATE
    Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test ${QRENCODE_LIBRARY}
)
add_test(NAME qrcodeprovider_test COMMAND qrcodeprovider_test)

add_executable(configmanager_test
    configmanager_test.cpp
    ${CMAKE_SOURCE_DIR}/IPS4MCO/engine/configmanager.cpp
    ${CMAKE_SOURCE_DIR}/IPS4MCO/engine/configmanager.h
    ${CMAKE_SOURCE_DIR}/config_manager/configmanager.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/ibasictype.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/icomplextype.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/itype.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/type/array_t.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/type/bool_t.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/type/int_t.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/type/object_t.cpp
    ${CMAKE_SOURCE_DIR}/config_manager/type/string_t.cpp
)
target_include_directories(configmanager_test PRIVATE
    ${CMAKE_SOURCE_DIR}
    ${CMAKE_SOURCE_DIR}/IPS4MCO
    ${CMAKE_SOURCE_DIR}/config_manager
    ${CMAKE_SOURCE_DIR}/config_manager/type
)
target_compile_definitions(configmanager_test PRIVATE PROJECT_SOURCE_DIR=\"${CMAKE_SOURCE_DIR}\")
target_link_libraries(configmanager_test PRIVATE Qt6::Core Qt6::Test)
add_test(NAME configmanager_test COMMAND configmanager_test)
