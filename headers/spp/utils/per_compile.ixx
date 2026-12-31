module;
#include <spp/macros.hpp>

export module spp.utils.per_compile;
import spp.utils.types;
import std;

namespace spp::utils {
  /// What "EmptyPerCompile" empties: each registers itself as it is made.
  SPP_EXP_CLS class PerCompileBase {
  public:
    PerCompileBase();
    PerCompileBase(PerCompileBase const &) = delete;
    auto operator=(PerCompileBase const &) -> PerCompileBase& = delete;

    virtual auto Empty() -> void = 0;

  protected:
    ~PerCompileBase() = default;
  };

  /// A static that belongs to one compile: a cache naming its scopes, symbols
  /// or identities. Any static that does is held in one, so that it is emptied
  /// with the compile ("ScopeTree"'s destructor). Kept, it would answer the
  /// next compile in the process with whatever is at a freed address.
  SPP_EXP_CLS template <typename T>
  class PerCompile final : public PerCompileBase {
    T _Value = T();

  public:
    auto Empty() -> void override { _Value = T(); }

    auto operator*() -> T& { return _Value; }
  };

  /// Empty every "PerCompile", as a compile ends.
  SPP_EXP_FUN auto EmptyPerCompile() -> void;
}
