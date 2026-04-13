// ============================================================================
// pod5_loader_selector.h - Loader version selector
// ============================================================================
// Modify the definition below to select version (only one can be selected)

#define USE_LOADER_VERSION 6  // Change to 1, 2, 3, 4, 5, or 6

// Version descriptions:
// 1 = Original code (baseline)
// 2 = Minimal optimization version
// 3 = Streaming producer-consumer (for large files)
// 4 = Fast fix version (full memory buffer, small files)
// 5 = Fast fix V2 (dynamic task scheduling)
// 6 = Auto-detect version (recommended! automatically detects SSD/HDD and selects optimal strategy)⭐⭐⭐

// ============================================================================

#if USE_LOADER_VERSION == 1
  // Version 1: Original code
  #define LOADER_CALL(loader, path, start, end, ds, prefix, tn, sp, segs, names) \
      { Pod5Loader loader(path); loader.load_ada_segs_range(path, start, end, ds, prefix, tn, sp, segs, names); }

#elif USE_LOADER_VERSION == 2
  // Version 2: Minimal optimization
  #include "pod5_minimal_fix.cpp"
  #define LOADER_CALL(loader, path, start, end, ds, prefix, tn, sp, segs, names) \
      MinimalFixPod5Loader::load_ada_segs_minimal(path, start, end, ds, prefix, tn, sp, segs, names)

#elif USE_LOADER_VERSION == 3
  // Version 3: Streaming producer-consumer
  #include "pod5_streaming_loader.cpp"
  #define LOADER_CALL(loader, path, start, end, ds, prefix, tn, sp, segs, names) \
      StreamingPod5Loader::load_ada_segs_streaming(path, start, end, ds, prefix, tn, sp, segs, names)

#elif USE_LOADER_VERSION == 4
  // Version 4: Fast fix (full memory buffer)
  #include "pod5_fast_fix.cpp"
  #define LOADER_CALL(loader, path, start, end, ds, prefix, tn, sp, segs, names) \
      FastPod5Loader::load_ada_segs_fast_range(path, start, end, ds, prefix, tn, sp, segs, names)

#elif USE_LOADER_VERSION == 5
  // Version 5: Fast fix V2 (dynamic task scheduling)
  #include "pod5_fast_fix_v2.cpp"
  #define LOADER_CALL(loader, path, start, end, ds, prefix, tn, sp, segs, names) \
      FastPod5LoaderV2::load_ada_segs_fast_v2(path, start, end, ds, prefix, tn, sp, segs, names)

#elif USE_LOADER_VERSION == 6
  // Version 6: Auto-detect (automatically detects disk type and selects optimal strategy)
  #include "pod5_auto_detect.cpp"
  #define LOADER_CALL(loader, path, start, end, ds, prefix, tn, sp, segs, names) \
      AutoDetectPod5Loader::load_ada_segs_auto_detect(path, start, end, ds, prefix, tn, sp, segs, names)

#else
  #error "USE_LOADER_VERSION must be 1, 2, 3, 4, 5, or 6"
#endif
