#pragma once

#include <sle/engine.hpp>
#include <sle/internal/ast.hpp>

#include <string>
#include <unordered_set>
#include <vector>

// Diagnostics of the building and the drawing of a frame.
namespace sle {

// --------------------------------------------------------------------------
// Runtime diagnostics, once per cause.
// --------------------------------------------------------------------------
class RuntimeLog
{
  public:
    void warn(const ast::Pos& pos, const std::string& message);
    std::vector<Diagnostic> take();

  private:
    std::unordered_set<std::string> seen_;
    std::vector<Diagnostic> diagnostics_;
};

}   // namespace sle
