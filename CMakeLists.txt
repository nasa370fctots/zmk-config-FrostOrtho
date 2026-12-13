# KeyGlance 用：いま入っているレイヤーを Raw HID でパソコンに知らせる
if (CONFIG_KEYGLANCE_LAYER_REPORT)
  zephyr_library()
  zephyr_library_sources(src/layer_report.c)
  zephyr_include_directories(${APPLICATION_SOURCE_DIR}/include)
endif()
