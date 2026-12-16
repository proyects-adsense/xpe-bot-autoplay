#pragma once

#include "actor.h"

namespace xpe::internal {

class EntityReader final {
public:
    RuntimeSnapshot Read() const;

private:
    bool ReadActor(std::uintptr_t entity, Actor& actor) const;
    bool ReadWorldPosition(std::uintptr_t entity, Vec2& position) const;
    bool TryVector(EntityListSnapshot& snapshot, std::uintptr_t header,
                   std::uint32_t count, std::uintptr_t entries,
                   const char* layout) const;
    void TryHeader(EntityListSnapshot& snapshot, std::uintptr_t header) const;
    void TryManagerLocal(EntityListSnapshot& snapshot, std::uintptr_t manager) const;
};

}  // namespace xpe::internal
