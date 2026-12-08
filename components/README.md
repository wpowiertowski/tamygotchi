# components

ESP-IDF components shared by the lab's apps. Every `idf` app's top-level `CMakeLists.txt` adds this directory to `EXTRA_COMPONENT_DIRS`.

One rule: code moves here when a second app needs it, not before. Until then it lives in the app that uses it.
