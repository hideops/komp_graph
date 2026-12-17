# Лабораторная работа №4 — Shadow Mapping

Проект основан на предыдущей лабораторной Vulkan. Сохранены материалы, текстуры, анимация, ImGui и существующий рендеринг основной сцены.

## Что добавлено
- Shadow map формата `VK_FORMAT_D32_SFLOAT` размером 2048×2048.
- Отрисовка карты глубины каждый кадр через Vulkan 1.3 Dynamic Rendering (`vkCmdBeginRendering` / `vkCmdEndRendering`), без `VkRenderPass` и `VkFramebuffer` для shadow pass.
- Отдельный depth-only pipeline и вершинный шейдер `shadow.vert`.
- Сэмплер сравнения глубины: `compareEnable = VK_TRUE`, `compareOp = VK_COMPARE_OP_LESS`.
- `sampler2DShadow` в основном fragment shader.
- Направленный свет с `lookAtRH` и ортографической проекцией.
- Пол, на котором видны тени от двух анимируемых октаэдров.
- ImGui-параметры `Shadow orthographic area` и `Shadow depth bias`.

## Сборка (macOS / Vulkan SDK)
```bash
cmake --preset debug
cmake --build build-debug
./build-debug/vulkan-starter-app
```

Требуется Vulkan SDK с поддержкой Vulkan 1.3 и `glslc`. Если в системе нет подходящего Vulkan 1.3 устройства/драйвера, приложение сообщит об ошибке выбора физического устройства.
