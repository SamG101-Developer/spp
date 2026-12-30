module;
#include <spp/macros.hpp>

export module spp.analyse.scopes.instances;
import spp.analyse.scopes.type_key;
import spp.utils.types;
import std;

use(spp::analyse::scopes, class Scope);
use(spp::analyse::scopes, class InstanceStore);
use(spp::analyse::scopes, struct ClsInstance);
use(spp::analyse::scopes, struct FnInstance);
use(spp::analyse::scopes, struct TypeSymbol);
use(spp::asts, struct Ast);
use(spp::asts, struct ClassPrototypeAst);
use(spp::asts, struct FunctionPrototypeAst);

/// One generic instantiation of a class. Its scope is in the scope tree, beside
/// its template's ("TypeSymbol::LinkedScope").
SPP_EXP_CLS struct spp::analyse::scopes::ClsInstance {
  /// Filed with it, before it is made: what is analysed to make it can name it.
  TypeSymbol *Symbol = nullptr;

  /// The substituted prototype, which its scope points into. Null while its
  /// attributes wait for the template's ("InstanceStore::AwaitingFields").
  Unique<ClassPrototypeAst> Proto;

  ClsInstance();
  ~ClsInstance();
  ClsInstance(ClsInstance const &) = delete;
  auto operator=(ClsInstance const &) -> ClsInstance& = delete;
};

/// One generic instantiation of a function: found again by its arguments,
/// without which every resolution of the same call would mint a fresh one, and
/// the declaration generated for one would not be findable from another.
SPP_EXP_CLS struct spp::analyse::scopes::FnInstance {
  /// A copy of the mock "sup" block's scope, which every symbol this
  /// instantiation bound is in. "Proto"'s own scope is the one inside it.
  Unique<Scope> OwnedScope;
  Unique<FunctionPrototypeAst> Proto;

  /// What it is an instance of.
  FunctionPrototypeAst *Template = nullptr;
  bool IsConcrete = false;

  /// Whether a call has been resolved to it. One is built to check a call
  /// against one overload before it is known which overload the call makes; one
  /// no call chose is kept (it is found again for the same arguments, and what
  /// its analysis registered may point into its scope) but is never analysed,
  /// declared or emitted.
  bool IsRequired = false;

  /// The instantiation whose body asked for it; null for code no instantiation
  /// made.
  FnInstance const *RequestedBy = nullptr;

  /// Where the call that first required it is; null when it was required other
  /// than by a call.
  Shared<Ast const> RequiredAt;

  /// How many instantiations of its template its request passed through, itself
  /// included: "f[T]" asking for "f[Vec[T]]" is one deeper, however much else
  /// ran between them.
  std::size_t Depth = 1;

  /// The outermost instantiation whose request reaches this one through calls
  /// ("RequestedBy" while it was "RequiredAt" a call): its call is the one
  /// written by whoever asked for it all.
  SPP_ATTR_NODISCARD auto OutermostRequest() const -> FnInstance const*;

  FnInstance();
  ~FnInstance();
  FnInstance(FnInstance const &) = delete;
  auto operator=(FnInstance const &) -> FnInstance& = delete;
};

namespace spp::analyse::scopes {
  /// The instances of one template, by the identity of their arguments: open
  /// ones too ("f[T=T]" called from two generic contexts is two, one per "T").
  /// Walked in the order they were made, during which more can be: a list never
  /// moves what it holds.
  SPP_EXP_CLS template <typename T>
  class InstanceList {
    std::list<T> _Made;
    Map<TypeId, T*> _ById;

  public:
    /// The one filed under "id", or null.
    SPP_ATTR_NODISCARD auto Find(const TypeId id) const -> T* {
      const auto it = _ById.find(id);
      return it != _ById.end() ? it->second : nullptr;
    }

    /// File one under "id", for the caller to fill in.
    auto Add(const TypeId id) -> T& {
      auto &made = _Made.emplace_back();
      _ById.insert_or_assign(id, &made);
      return made;
    }

    auto begin() { return _Made.begin(); }
    auto end() { return _Made.end(); }
  };
}

/// Every generic instance of a compile. A template points at its own list
/// ("Instances", null until it has one), which outlives it: a template can go
/// before the compile ends (one in a function's body, rebuilt per instance).
SPP_EXP_CLS class spp::analyse::scopes::InstanceStore {
  std::list<InstanceList<ClsInstance>> _Classes;
  std::list<InstanceList<FnInstance>> _Functions;

  /// The required functions whose bodies have not been analysed, from "_Next"
  /// on.
  Vec<FnInstance*> _Queue;
  std::size_t _Next = 0;

public:
  /// A class's instance made before its template's attributes were worked out,
  /// which its own are read from, and the name that asked for it.
  struct Awaiting {
    ClsInstance *Made;
    Shared<asts::Ast const> QueriedAt;
  };
  Vec<Awaiting> AwaitingFields;

  /// The template's instances, made empty if it has none yet.
  auto Of(TypeSymbol &tmpl) -> InstanceList<ClsInstance>&;
  auto Of(FunctionPrototypeAst &tmpl) -> InstanceList<FnInstance>&;

  /// Queue a function's body to be analysed. Once each, as it is required.
  auto Enqueue(FnInstance &made) -> void;

  /// Take the next one queued, in the order they were required, so an error in
  /// one is reported against its own call before those of later ones. Null when
  /// none is left.
  auto TakeNext() -> FnInstance*;

  InstanceStore();
  ~InstanceStore();
  InstanceStore(InstanceStore const &) = delete;
  auto operator=(InstanceStore const &) -> InstanceStore& = delete;
};
