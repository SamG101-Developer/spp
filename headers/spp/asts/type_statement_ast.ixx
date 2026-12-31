module;
#include <spp/macros.hpp>

export module spp.asts.type_statement_ast;
import spp.analyse.utils.on_demand;
import spp.asts.ast;
import spp.asts.ast_kind;
import spp.asts.module_member_ast;
import spp.asts.statement_ast;
import spp.asts.sup_member_ast;
import spp.asts.type_ast;
import spp.asts.meta.compiler_meta_data;
import spp.asts.mixins.visibility_enabled_ast;
import spp.asts.utils.declared_type;
import spp.utils.types;
import std;

use_common(TypeStatementAst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct AnnotationAst);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct TokenAst);
use(spp::asts, struct TypeIdentifierAst);
use(spp::asts, struct UseStatementAst);

use_alias(spp::asts, TypeAst);
use_alias(spp::asts::meta, TypeDepth);

/// Aliases a type to a new name in this scope. Generic
/// parameters allow aliasing more complex types, such as
/// vectors or partially specialized hash maps, for example
/// "type SecureByteMap[T] = std::collections::HashMap[K=Byte,
/// V=T, A=SecureAlloc[(K, V)]]".
SPP_EXP_CLS struct spp::asts::TypeStatementAst final :
  StatementAst, ModuleMemberAst, SupMemberAst, mixins::VisibilityAst {
  SPP_GCC_VTABLE_FIX
  SPP_AST_KEY_FUNCTIONS(TypeStatementAst);

  /// The annotations applied to this type statement; typically
  /// access modifiers.
  Vec<Unique<AnnotationAst>> Annotations;

  /// The "type" token that starts this statement.
  Unique<TokenAst> TokType;

  /// The type being defined: for "type Str = std::Str", this is
  /// "Str".
  Shared<TypeIdentifierAst> NewType;

  /// The generic parameters for the new type. For example,
  /// "type MyVector[T] = Vec[T, A=SomeAlloc]" defines "T" as a
  /// generic internal to this type statement only.
  Shared<GenericParameterGroupAst> GnParamGroup;

  /// The "=" token separating the new type from the old type.
  Unique<TokenAst> TokAssign;

  /// The type this statement aliases: the "std::Str" of "type
  /// Str = std::Str". It resolves only as far as "Self"; what it
  /// is once the chain of aliases behind it has been followed is
  /// kept on the symbol ("AliasInfo::Resolved").
  utils::DeclaredType OldType;

  TypeStatementAst(
    decltype(Annotations) &&annotations,
    decltype(TokType) &&tok_type,
    decltype(NewType) new_type,
    decltype(GnParamGroup) &&generic_param_group,
    decltype(TokAssign) &&tok_assign,
    Shared<TypeAst> old_type);

  ~TypeStatementAst() override;

  auto PreProcess(Opt<Ast&> ctx) -> void override;

  auto DeclareNames(ScopeManager &sm, CompilerMetaData &) -> void override;

  auto Analyse(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto QueryCompTime(ScopeManager &sm, CompilerMetaData &meta) -> void override;

  auto MarkFromUseStatement() -> void;

  /// What "alias" is written as, and the parameters it has: one taking them from
  /// its target ("type B = A") has none until that is read. Asked for where it
  /// is looked up ("Scope::FindTypeSymbol"). Nothing for a copy made per
  /// instantiation of a generic block, which is worked out where it is made, or
  /// for one being worked out now.
  auto QueryWritten(TypeSymbol const &alias) -> void;

  /// The type "alias" is, asked for at "site": linked, unless its target names
  /// a value that cannot be read yet. Its parameters are not resolved with it:
  /// what solves its arguments asks for theirs. Nothing for what "QueryWritten"
  /// skips.
  auto QueryTarget(
    TypeSymbol const &alias, Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// Whether the target is being analysed now: what asks for it then is part
  /// of it.
  SPP_ATTR_NODISCARD auto IsLinking() const -> bool { return _TargetPart.IsRunning(); }

private:
  bool _FromUseStatement;
  Shared<TypeSymbol> _AliasSymbol;

  /// What is worked out about the target, each once and in this order: when
  /// asked for, or in analysis.
  analyse::utils::on_demand::DeclPart _WrittenPart;
  analyse::utils::on_demand::DeclPart _TargetPart;

  /// The target followed to the class it ends at, and the parameters it gives
  /// this alias attached. "sm" stands in this statement's scope, as below.
  auto _AnalyseWritten(
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// The target analysed where it is written, flattened by identity, and linked
  /// to. Put off while it names a value that cannot be read yet: asked for
  /// again by what names this alias once one can, or by analysis.
  auto _AnalyseTarget(
    ScopeManager &sm, CompilerMetaData &meta) -> void;

  /// Ask for "part", unless it has begun.
  auto _Query(
    analyse::utils::on_demand::DeclPart &part, auto (TypeStatementAst::*work)(ScopeManager &, CompilerMetaData &) -> void,
    Ast const &site, ScopeManager const &sm, CompilerMetaData const &meta, TypeDepth depth) -> void;

  /// Record the target as written for the resolution index, which
  /// is what the editor navigates from. Only while indexing; nothing
  /// else needs it.
  auto _IndexWrittenTarget(
    ScopeManager &sm, CompilerMetaData &meta) const -> void;

  /// The scope this declaration opened ("GetAstScope").
  Scope *_Scope = nullptr;

  auto _ScopeSlot() -> Scope** override;
};

SPP_GCC_VTABLE_FIX_IMPL(spp::asts::TypeStatementAst)
