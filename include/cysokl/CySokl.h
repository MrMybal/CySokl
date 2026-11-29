// CySokl - CySokl.h
// Umbrella header: includes the whole public API. Prefer the granular headers in hot include paths.
//
// Copyright (c) 2026 MrMybal CyberAlien - MIT License
#pragma once

#include "cysokl/platform/Platform.h"
#include "cysokl/platform/Macros.h"
#include "cysokl/platform/Endian.h"
#include "cysokl/platform/Cpu.h"

#include "cysokl/types/Primitives.h"
#include "cysokl/types/BitFlags.h"
#include "cysokl/types/Version.h"
#include "cysokl/types/Status.h"
#include "cysokl/types/Handle.h"
#include "cysokl/types/HandlePool.h"
#include "cysokl/types/Uuid.h"
#include "cysokl/types/Delegate.h"

#include "cysokl/hash/Hash.h"
#include "cysokl/hash/Name.h"

#include "cysokl/containers/Span.h"
#include "cysokl/containers/SmallVector.h"
#include "cysokl/containers/FixedVector.h"
#include "cysokl/containers/RingBuffer.h"
#include "cysokl/containers/Bitset.h"

#include "cysokl/memory/AlignedAlloc.h"
#include "cysokl/memory/ScopeGuard.h"

#include "cysokl/diag/Assert.h"
