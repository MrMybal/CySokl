// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#include "cysokl/diag/Trace.h"

// Neither SDK headers, declared metric IDs nor argument evaluation are needed in OFF builds.
CYSOKL_TRACE_VALUE_DEFINE(kAbsentMetric, missingName(), missingUnit(), MissingType);

int main() {
    int effects = 0;
    CYSOKL_TRACE_SCOPE(++effects);
    CYSOKL_TRACE_LOG(MissingLevel, missingCategory(), ++effects);
    CYSOKL_TRACE_VALUE_SET(kAbsentMetric, ++effects);
    return effects;
}
