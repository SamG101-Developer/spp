module;
#include <spp/macros.hpp>

export module spp.asts.local_variable_ast;
import spp.asts.ast;
import spp.utils.types;
import llvm;
import std;

use_common(LocalVariableAst);
use(spp::analyse::scopes, struct TypeRef);
use(spp::asts, struct ExpressionAst);
use(spp::asts, struct IdentifierAst);

namespace spp::asts {
  /// What a local binding's code is generated from
  /// ("LocalVariableAst::CodeGen"): the value to generate ("Value", a "let"'s),
  /// or one already generated ("Precomputed": a parameter's argument, a "case"
  /// subject, which wins over "Value"), or neither ("let x: T"); and the type
  /// its storage holds ("Type", an initialised "let"'s, recorded in analysis),
  /// or null for the binding symbol's own (a parameter, "let x: T"). Given by
  /// whatever declares the binding: a "let", a parameter.
  SPP_EXP_CLS struct LocalInit {
    ExpressionAst *Value = nullptr;
    llvm::Value *Precomputed = nullptr;
    analyse::scopes::TypeRef const *Type = nullptr;
  };
}

SPP_EXP_CLS struct spp::asts::LocalVariableAst : Ast {
  LocalVariableAst();

  ~LocalVariableAst() override;

  /// The name this is matched by in the pattern around it: the attribute an
  /// object destructure's element reads ("val" for "val as v"), not always what
  /// it binds ("BoundNames").
  SPP_ATTR_NODISCARD virtual auto ExtractName() const -> Shared<IdentifierAst>;

  /// The names this binds, at any depth and in order, as the code after it
  /// sees them: "v" for "val as v".
  SPP_ATTR_NODISCARD virtual auto BoundNames() const -> Vec<IdentifierAst const*>;

  /// Whether this pattern takes a value out of what it is
  /// matched against, rather than only testing it. A name
  /// binds what it stands for unless it asks for it through a
  /// borrow, which leaves the value where it was; a literal,
  /// an expression, a skip and an "else" all only look. A
  /// destructure binds if any of its elements does, so one
  /// made only of skips is a shape test and takes nothing.
  SPP_ATTR_NODISCARD virtual auto BindsByMove() const -> bool;

  auto MarkFromCasePattern() -> void;

  SPP_ATTR_NODISCARD auto IsFromCasePattern() const -> bool;

  /// Generate the binding from "init": its storage, its value, and the names it declares. A name and a destructure
  /// bind; any other element (a skip, a literal part) binds nothing. The generic stage is not used for a binding,
  /// which has nothing to generate without its "init".
  using Ast::CodeGen;
  virtual auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, LlvmCtx &ctx, LocalInit const &init) -> void;

protected:
  bool _FromCasePattern;
};
