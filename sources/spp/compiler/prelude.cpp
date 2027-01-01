module spp.compiler.prelude;
import spp.asts.ast;
import spp.asts.expression_ast;
import spp.asts.module_implementation_ast;
import spp.asts.module_prototype_ast;
import spp.asts.type_ast;
import spp.asts.use_statement_ast;
import spp.asts.use_statement_variable_ast;
import spp.asts.utils.ast_utils;
import spp.utils.types;
import std;

// Defined here, not inline in the interface: MSVC emits no definition
// for an exported inline variable with a dynamic initialiser.
// "F128" is compiled only where SPP-STL declares it (its "!cfg" in
// "std/number.spp", float-upgrade L1): the two conditions must match. It names
// "cfg" in full, as a module this is copied into may have a "cfg" of its own.
const spp::Str spp::compiler::kPrelude = R"(
use std::annotations::annotation
use std::annotations::public
use std::annotations::package
use std::annotations::protected
use std::annotations::private
use std::annotations::virtual_method
use std::annotations::abstract_method
use std::annotations::ffi
use std::annotations::conv
use std::annotations::zero_type
use std::annotations::must_use
use std::annotations::extends
use std::annotations::test
use std::annotations::cfg
use std::annotations::Annotation
use std::mem::ops::drop
use std::threading::thread::spawn
use std::string::Str
use std::string_view::StrView
use std::boolean::Bool
use std::char::Char
use std::number::U8
use std::number::U16
use std::number::U32
use std::number::U64
use std::number::U128
use std::number::U256
use std::number::USize
use std::number::S8
use std::number::S16
use std::number::S32
use std::number::S64
use std::number::S128
use std::number::S256
use std::number::SSize
use std::number::F8
use std::number::F16
use std::number::F32
use std::number::F64
!std::annotations::cfg(os="linux", pointer_width="64") use std::number::F128
use std::void::Void
use std::option::Opt
use std::option::None
use std::option::Some
use std::result::Res
use std::result::Pass
use std::result::Fail
use std::array::Arr
use std::vector::Vec
use std::tuple::Tup
use std::single::Single
use std::function::FunRef
use std::function::FunMut
use std::function::FunMov
use std::cast::From
use std::generator::Gen
use std::generator::GenOnce
use std::copy::Copy
use std::view::View
use std::future::Fut
)";

auto spp::compiler::PreludeFor(
  asts::ModulePrototypeAst const &prelude,
  Vec<Str> const &ns_parts) -> Vec<Unique<asts::Ast>> {
  // The module's namespace as a path is written, with the trailing "::" so
  // "std::str" does not match "std::string::Str".
  auto own = Str();
  for (auto const &part : ns_parts) { own += part + "::"; }

  // Copy every line but a "use" of a name directly in that namespace; one in a
  // namespace nested below it is another module's.
  auto lines = Vec<Unique<asts::Ast>>();
  for (auto const &line : prelude.Impl->Members) {
    // A type is imported by one node, and a function or annotation by another.
    const auto type = line->To<asts::UseStatementAst>();
    const auto path = type != nullptr
      ? type->OldType->ToString()
      : line->As<asts::UseStatementVariableAst>()->OldVar->ToString();
    if (path.starts_with(own) and path.find("::", own.length()) == Str::npos) { continue; }

    // Each module's is a node of its own, not another view of the prelude's.
    lines.emplace_back(asts::AstDuplicate(*line));
  }
  return lines;
}
