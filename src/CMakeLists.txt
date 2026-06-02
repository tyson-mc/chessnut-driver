set(SDK_FILES ../EasyLink/sdk/EasyLink.cpp ../EasyLink/sdk/EasyLink.h ../EasyLink/sdk/easy_link_c.cpp ../EasyLink/sdk/easy_link_c.h)

add_executable(driver main.cpp  )
target_include_directories(driver PRIVATE ${CMAKE_SOURCE_DIR}/lib/include)
target_link_libraries(driver 
    ${CMAKE_SOURCE_DIR}/lib/easylink_static.lib
    ${CMAKE_SOURCE_DIR}/lib/hidapi.lib
)