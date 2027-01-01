#pragma once
#include "core/mods/story_patch.h"
#include "core/scripting/csb.h"
#include <memory>

namespace pal4::story {
struct NodeProgram;
using Image=std::shared_ptr<const portable::CsbModule>;
// Original is always the unmodified CSB. Existing policy edits in candidate
// are retained unless a second writer disagrees on the same literal.
Image Apply(const Patches&,std::string_view module,const Image& original,const Image& candidate);
Image Mark(const NodeProgram&,std::string_view module,const Image& original,const Image& candidate);
}
