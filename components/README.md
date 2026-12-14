# components

ESP-IDF components shared by the lab's apps. Every `idf` app's top-level `CMakeLists.txt` adds this directory to `EXTRA_COMPONENT_DIRS`.

One rule: code moves here when a second app needs it, not before. Until then it lives in the app that uses it.

| Component | What |
|---|---|
| [`lab_pmu`](lab_pmu/include/lab_pmu.h) | The power chip's outputs: `lab_pmu_keep_rails()` keeps what an app needs and switches the rest off. Every `idf` app calls it at every start (apps/README.md) |
