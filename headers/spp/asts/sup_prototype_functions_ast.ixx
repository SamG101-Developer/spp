module;
#include <spp/macros.hpp>

export module spp.asts.sup_prototype_functions_ast;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.codegen.llvm_ctx;
import spp.utils.types;
import llvm;
import std;

use_common(SupPrototypeFunctionsAst);
use(spp::analyse::scopes, class Scope);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct SupImplementationAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeAst);

/// A superimposition of methods over a type, used to add
/// behaviour to a type. For example, to extend the "std::Str"
/// type with additional methods:
///
///   sup std::Str {
///       fun to_upper() -> std::Str { ... }
///   }
SPP_EXP_CLS struct spp::asts::SupPrototypeFunctionsAst final : Ast, ModuleMemberAst {
  SPP_AST_KEY_FUNCTIONS_NEVER_CLONED(SupPrototypeFunctionsAst);

  /// The annotations on the superimposition: "!cfg" compiles
  /// the whole block only for the builds it names.
  Vec<Unique<AnnotationAst>> Annotations;

  /// The "sup" keyword that starts the superimposition.
  Unique<TokenAst> TokSup;

  /// The generics available for this superimposition, used to
  /// superimpose over generic types (all generics must be used
  /// by the type being extended).
  Unique<GenericParameterGroupAst> GnParamGroup;

  /// The name of the type being extended. This type gains the
  /// methods defined in the body of this superimposition.
  Shared<TypeAst> Name;

  /// The body of the superimposition: the methods (each a
  /// FunctionPrototypeAst) being added to the type.
  Unique<SupImplementationAst> Impl;

  SupPrototypeFunctionsAst(
    decltype(Annotations) &&annotations,
    decltype(TokSup) &&tok_sup,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(Name) name,
    decltype(Impl) &&impl);

  ~SupPrototypeFunctionsAst() override;

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto CheckMemory(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto PreCodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  auto CodeGen(ScopeManager &sm, CompilerMetaData &meta, codegen::LlvmCtx &ctx) -> llvm::Value* override;

  /// The block's header, asked for by what matches it
  /// ("sup_blocks::QueryHeader").
  auto QueryHeader(ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  SPP_ATTR_NODISCARD auto HeaderPart() const -> analyse::utils::on_demand::DeclPart const& { return _HeaderPart; }

private:
  /// The type the block is over, and its members' types. Put off
  /// while either names a value that cannot be read yet, and asked for when the
  /// block is matched ("sup_blocks::QueryHeader").
  analyse::utils::on_demand::DeclPart _HeaderPart;

  auto _AnalyseHeader(ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The scope this declaration opened ("GetAstScope").
  Scope *_Scope = nullptr;

  auto _ScopeSlot() -> Scope** override;
};
