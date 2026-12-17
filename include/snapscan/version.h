#pragma once

// Zentrale Produktversion (siehe CMakeLists.txt: SNAPSCAN_PRODUCT_VERSION).
// Der Build uebersetzt den Makrowert als C-String-Literal.

#ifndef SNAPSCAN_PRODUCT_VERSION
#error "SNAPSCAN_PRODUCT_VERSION muss vom Buildsystem definiert werden (CMakeLists.txt)."
#endif

#define SNAPSCAN_WIDEN_IMPL_(x) L##x
#define SNAPSCAN_WIDEN_(x) SNAPSCAN_WIDEN_IMPL_(x)
// SNAPSCAN_PRODUCT_VERSION ist bereits ein String-Literal; fuer Wide-Strings
// wird das Literal praefixiert.
#define SNAPSCAN_PRODUCT_VERSION_W SNAPSCAN_WIDEN_(SNAPSCAN_PRODUCT_VERSION)
