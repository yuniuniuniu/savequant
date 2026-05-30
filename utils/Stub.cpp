// Placeholder translation unit so quant_core has at least one source file
// before feature modules attach their own .cpp via target_sources(). This
// keeps the build graph consistent across renovation commits.

namespace quant::detail
{
extern const char QuantCoreBuildAnchor[];
const char QuantCoreBuildAnchor[] = "quant_core";
}  // namespace quant::detail
