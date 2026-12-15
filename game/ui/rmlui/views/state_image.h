#pragma once
#include <memory>
namespace Rml {class ElementInstancer;}
namespace pal4::rmlui::detail {
std::unique_ptr<Rml::ElementInstancer> CreateStateImageInstancer();
}
