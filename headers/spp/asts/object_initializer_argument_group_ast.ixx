module;
#include <spp/macros.hpp>

export module spp.asts.object_initializer_argument_group_ast;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.utils.types;
import std;

use_common(ObjectInitializerArgumentGroupAst);
use(spp::asts, struct ObjectInitializerArgumentAst);
use(spp::asts, struct ObjectInitializerArgumentKeywordAst);
use(spp::asts, struct ObjectInitializerArgumentShorthandAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// A group of shorthand or keyword arguments in an object
/// initializer.
SPP_EXP_CLS struct spp::asts::ObjectInitializerArgumentGroupAst final : Ast {
  SPP_GCC_VTABLE_FIX

  SPP_AST_KEY_FUNCTIONS(ObjectInitializerArgumentGroupAst);

  /// The "(" token opening the argument group.
  Unique<TokenAst> TokL;

  /// The arguments in the group, which can be both shorthand
  /// and keyword arguments.
  Vec<Unique<ObjectInitializerArgumentAst>> Args;

  /// The ")" token closing the argument group.
  Unique<TokenAst> TokR;

  /// The type being initialised, generics and all: given by the
  /// object initializer, as written for "AnalyseArgs", and as
  /// it resolved for stage 7.
  Shared<TypeAst> InitType;

  /// The object initializer's own ("ObjectInitializerAst::IsWritten"): one the compiler built, as from an identity,
  /// may name attributes that cannot be named where it is.
  bool IsWritten = false;

  static auto NewEmpty() -> Unique<ObjectInitializerArgumentGroupAst>;

  ObjectInitializerArgumentGroupAst(
    decltype(TokL) &&tok_l,
    decltype(Args) &&args,
    decltype(TokR) &&tok_r);

  ~ObjectInitializerArgumentGroupAst() override;

  /// The arguments themselves, before the type's generics are
  /// inferred from them. Stage 7 checks them against the type.
  auto AnalyseArgs(ScopeManager &sm, CompilerMetaData &meta) -> void;

  auto Stage7_AnalyseSemantics(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto Stage8_CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto GetAutoFillArg() -> ObjectInitializerArgumentShorthandAst*;

  auto GetNonAutoFillArgs() -> Vec<ObjectInitializerArgumentAst*>;

  auto GetShorthandArgs() -> Vec<ObjectInitializerArgumentShorthandAst*>;

  auto GetKeywordArgs() -> Vec<ObjectInitializerArgumentKeywordAst*>;

};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::ObjectInitializerArgumentGroupAst)
