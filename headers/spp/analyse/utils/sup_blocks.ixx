module;
#include <spp/macros.hpp>

export module spp.analyse.utils.sup_blocks;
import spp.analyse.scopes.type_key;
import spp.asts.meta.compiler_meta_data;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, struct GenericSubst);
use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::utils::on_demand, class DeclPart);
use(spp::analyse::scopes, struct ScopeTree);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct GenericParameterGroupAst);
use(spp::asts, struct TypeAst);

use_alias(spp::asts::meta, CompilerMetaData);

/// What the two "sup" blocks ("sup X { .. }", "sup X ext Y { .. }") do alike at each stage, each called with the scope
/// manager inside the block's own scope.
namespace spp::analyse::utils::sup_blocks {
  /// Whether "node" is a "sup" block: either"sup X { .. }"
  /// or "sup X ext Y { .. }" (a method's own "sup $m ext
  /// FunXxx" included).
  SPP_EXP_FUN auto IsSupBlock(
    Opt<Ast const&> node) -> bool;

  /// Whether "node" is a "sup" block as written: not a method's
  /// own "sup $m ext FunXxx".
  SPP_EXP_FUN auto IsWrittenSupBlock(
    Opt<Ast const&> node) -> bool;

  /// The "sup" block "scope" is in (itself included) as written:
  /// a method's own "sup $m ext FunXxx" block is passed over
  /// for the one it was written in. Null outside any.
  SPP_EXP_FUN auto EnclosingSupBlock(
    Scope const &scope) -> Scope const*;

  /// The type a "sup" block is over, resolved in the block ("FindHeadSymbol" of its name: the template for a generic
  /// one); null for any other scope.
  SPP_EXP_FUN auto OwnerSymOf(
    Scope const &block) -> TypeSymbol*;

  /// A "sup ext" block's super class, keyed in the block; null for any other scope. Not cached as "HeadTypeId" is: the
  /// super class is rewritten when the block is analysed (its "Self" substituted).
  SPP_EXP_FUN auto SuperClsIdOf(
    Scope const &block) -> scopes::TypeId;

  /// The scope of a "sup ext" block's super class (what is attached beside the block); null for any other scope, or
  /// one whose super class does not resolve.
  SPP_EXP_FUN auto SuperClsScopeOf(
    Scope const &block) -> Scope*;

  /// A "sup" or "sup ext" block's generic parameters; null for any other scope.
  SPP_EXP_FUN auto GnParamsOf(
    Scope const &block) -> GenericParameterGroupAst const*;

  /// The parameters of block "block" its head does not name ("b" in "sup [cmp a: U32, cmp b: U32] X[a] ext
  /// From[X[b]]"), by "ParamId": only a call binds them, through its super class. Read off the template.
  SPP_EXP_FUN auto CallBoundParamsOf(
    Scope const &block) -> Vec<std::uint64_t>;

  /// What block "b"'s parameters are in block "a"'s terms, where their patterns are one shape: "a"'s pattern binds
  /// "b"'s, constraints not read. A block's pattern is its head, and its super class too when both are "ext" blocks,
  /// so a parameter only the super class names ("b" in "From[X[b]]") is bound as a head's is. None where "a"'s
  /// pattern does not bind "b"'s. Read off the templates.
  SPP_EXP_FUN auto BlockBinding(
    Scope const &a, Scope const &b) -> Opt<GenericSubst>;

  /// Whether block "a" applies only to types block "b" applies to: "a"'s pattern ("BlockBinding") binds "b"'s, with
  /// "b"'s constraints met by what they are bound to ("sup [T: A and B] X[T]" is within "sup [T: A] X[T]", and "sup
  /// X[S32]" within both; "sup [cmp a, cmp b: U32 and b > a] X[a] ext From[X[b]]" within the same block without the
  /// constraint). Each is read as the template it was written as ("Scope::NonGnScope"), so no instance's bindings
  /// decide it. "bindings" gathers what "b"'s parameters are bound to, for a caller matching more against them. Of
  /// two blocks that both apply, the one within the other is the narrower.
  SPP_EXP_FUN auto IsWithin(
    Scope const &a, Scope const &b, scopes::GenericSubst &bindings) -> bool;

  /// Stage 2: a block's generic parameters may not be optional, and each must be named, by identity, in one of
  /// "naming_types" (the block's type, and an extension's supertype), so it can be inferred from them. With no naming
  /// types (a "$" mock block, whose parameters are the function's own), only the first is checked.
  SPP_EXP_FUN auto CheckGnParams(
    GenericParameterGroupAst const &params, Vec<TypeAst const*> const &naming_types,
    ScopeManager const &sm) -> void;

  /// Analyse the block's type ("name"), reject a borrow, qualify it in place, and re-register "Self" against the
  /// qualified name. "block" is where an error points. Answers the base symbol, or null for a type naming a value that
  /// cannot be read yet.
  SPP_EXP_FUN auto LoadTarget(
    Ast const &block, Shared<TypeAst> &name, ScopeManager &sm, CompilerMetaData &meta) -> TypeSymbol*;

  /// Whether "scope" is a block that adds to the type it is over: one in a module, or a "$" mock's.
  SPP_EXP_FUN auto IsFiledBlock(Scope const &scope) -> bool;

  /// File every block under the class it is over ("ScopeTree::NormalSupBlocks"), or with those over every type. Only
  /// its name's head is read, so nothing else needs to be known yet.
  SPP_EXP_FUN auto FileBlocks(scopes::ScopeTree &tree) -> void;

  /// A block's header ("SupPrototypeExtensionAst::_HeaderPart"), whether it, or that of the block a mock's is in, failed (in an
  /// editor's compile, which goes on), and asking for it.
  SPP_EXP_FUN auto HeaderPartOf(
    Scope const &block) -> on_demand::DeclPart const&;
  SPP_EXP_FUN auto HasFailed(
    Scope const &block) -> bool;
  SPP_EXP_FUN auto AskHeader(
    Scope const &block, ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// Ask for the header of every block there is, each after the one it is in.
  SPP_EXP_FUN auto AskHeaders(
    ScopeManager const &sm, CompilerMetaData const &meta) -> void;

  /// Ask for the header of the block a method's "$" mock block ("mock") is in,
  /// which says what "Self" is. Answers whether it does yet: not if that one was
  /// put off.
  SPP_EXP_FUN auto AskEnclosingHeader(
    Scope const &mock, ScopeManager const &sm, CompilerMetaData const &meta) -> bool;
}
