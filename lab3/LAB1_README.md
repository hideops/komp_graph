# Лаба 1, вариант 2: правильный октаэдр
Сборка (из корня проекта):
    source ~/VulkanSDK/1.4.321.0/setup-env.sh
    cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
    cmake --build build-debug --parallel 8
    ./build-debug/vulkan-starter-app
