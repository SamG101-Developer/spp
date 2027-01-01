module;
#include <spp/macros.hpp>

export module spp.analyse.utils.monomorphization;
import spp.analyse.scopes.type_key;
import spp.analyse.utils.packs;
import spp.asts.site;
import spp.asts.meta.compiler_meta_data;
import spp.utils.functions;
import spp.utils.ptr;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class ScopeManager);
use(spp::analyse::scopes, struct ScopeTree);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct FunctionPrototypeAst);
use(spp::asts, struct TypeAst);
use(spp::asts, struct TypeIdentifierAst);

use_alias(spp::analyse::scopes, TypeId);
use_alias(spp::asts::meta, CompilerMetaData);
use_alias(spp::asts::meta, TypeDepth);

namespace spp::analyse::utils::monomorphization {
  // Class instances.

  /// One level of class instantiation, for as long as it
  /// lives: one being analysed ("TypeIdentifierAst::Analyse")
  /// or made from its identity ("InstantiateForScope"). An
  /// instantiation that keeps nesting ("Box[T]" inside "Box"'s
  /// own "sup", with "T" bound to "Box[T]") never ends, so past
  /// 128 levels it is reported on "at", rather than left to
  /// overflow the stack.
  SPP_EXP_CLS class InstantiationDepth {
  public:
    explicit InstantiationDepth(TypeAst const &at);

  private:
    spp::utils::functions::ScopedAssign<std::size_t> _Depth;
  };

  /// Entry point for monomorphizing a type, which in turn uses a
  /// "cls" scope. It is the instance of the "old_cls_sym"'s
  /// representing type, under the arguments of the "type_part".
  SPP_EXP_FUN auto FindOrMakeClsInstance(
    TypeIdentifierAst &type_part, Shared<TypeSymbol> const &old_cls_sym,
    TypeId args_id, ScopeManager &sm,
    CompilerMetaData &meta) -> TypeSymbol*;

  // Superimposition instances.

  /// Make the instance of the "sup" block "old_sup_scope" for
  /// the class instance "new_cls_scope", bound to the arguments
  /// whose identity is "args_id", attached beside the block.
  SPP_EXP_FUN auto MakeSupInstance(
    Scope &old_sup_scope, Scope &new_cls_scope, TypeId args_id,
    ScopeManager const &sm, CompilerMetaData &meta) -> Tup<Scope*, Scope*>;

  // Function instances.

  /// The prototype a call to "fn_proto" with the arguments whose
  /// identity is "args_id" ("Scope::ArgsIdOf", keyed at the call;
  /// "GenericSolver::SolvedArgsId") resolves to: the template
  /// itself when they pin nothing, otherwise its substitution,
  /// built the first time it is reached. A call is checked against
  /// it before the call knows which overload it makes, so it is
  /// not required ("FunctionPrototypeAst::RequireInstance") -
  /// nothing analyses or emits it until a call chooses it.
  /// "pack" is what the call gives a variadic parameter, or null.
  SPP_EXP_FUN auto FindOrMakeFnInstance(
    FunctionPrototypeAst &fn_proto, Scope const &fn_scope, TypeId args_id,
    Opt<packs::GivenPack const&> pack, ScopeManager &sm, CompilerMetaData &meta)
    -> Tup<FunctionPrototypeAst*, Scope const*>;

  /// As "FindOrMakeFnInstance", for arguments already named (read
  /// off a "sup" block that binds them: a destructor, a function
  /// value, which gives a variadic parameter its "pack" as a call
  /// does), and require the instance, so it is analysed and
  /// emitted. "at" is what asked for it (a drop point), shown with an
  /// error in its body ("Instantiated here"); none for a request no
  /// source position stands for.
  SPP_EXP_FUN auto RequireFnInstance(
    FunctionPrototypeAst &fn_proto, Scope const &fn_scope, TypeId args_id,
    Opt<packs::GivenPack const&> pack, ScopeManager &sm, CompilerMetaData &meta, asts::Site at = {})
    -> FunctionPrototypeAst*;

  /// The instance of "fn_proto" for the arguments whose identity
  /// is "args_id", and "pack" (read in "scope"), once required ("RequireFnInstance"): the
  /// template itself when they pin nothing, and null when it has
  /// not been required.
  SPP_EXP_FUN auto FindRequiredFnInstance(
    FunctionPrototypeAst &fn_proto, TypeId args_id, Opt<packs::GivenPack const&> pack = Nullopt,
    Opt<Scope const&> scope = Nullopt) -> FunctionPrototypeAst*;

  // Instantiating on read.

  /// Give each class instance waiting for its template's attributes that "of"
  /// accepts its own ("InstanceStore::AwaitingFields"), once the template's are
  /// worked out.
  SPP_EXP_FUN auto ReadAwaitingFields(
    ScopeManager const &sm, FuncRef<bool(Scope const &)> of) -> void;

  /// The tree a read ("TypeRef::Of") makes an instantiation not made yet through ("InstantiateForScope"), from when the
  /// "sup" blocks are filed to the end of analysis, as one made after that would never be generated; none before and
  /// after ("ScopeTree::Stage::kReading").
  SPP_EXP_FUN auto TreeOnRead() -> Opt<ScopeTree&>;

  /// Make the instantiation "id" names where "scope" reads it (already
  /// read there). A class's is made from the identity itself, its
  /// arguments already named and solved; an alias's or a variant's
  /// name is analysed, as a name written there would be. Null when
  /// reading makes nothing now ("TreeOnRead"), or that
  /// fails.
  SPP_EXP_FUN auto InstantiateForScope(
    TypeId id, Scope const &scope) -> TypeSymbol*;

  // The drain.

  /// Analyse the body of every function instance required, and of
  /// those analysing them requires, until there are none left.
  SPP_EXP_FUN auto MonomorphiseToFixedPoint(
    ScopeManager &sm, CompilerMetaData &meta) -> void;
}
