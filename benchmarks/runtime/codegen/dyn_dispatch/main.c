#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static uint64_t hide_u64(uint64_t x) {
  volatile uint64_t v = x;
  return v;
}

/* A vtable laid out as S++'s is: the destructor, the size, the alignment, then the method slots. */
typedef struct {
  void (*drop)(void *);
  uint64_t size;
  uint64_t align;
  uint64_t (*area)(const void *);
} ShapeVtable;

/* A "dyn" pointer: the value's address beside its type's vtable, as "Single[dyn Shape]" and "Box<dyn Shape>" are. */
typedef struct { void *data; const ShapeVtable *vtable; } DynShape;

typedef struct { uint64_t side; } Square;
typedef struct { uint64_t w, h; } Rect;
typedef struct { uint64_t b, h; } Tri;

static uint64_t square_area(const void *s) { const Square *q = s; return q->side * q->side; }
static uint64_t rect_area(const void *s) { const Rect *r = s; return r->w * r->h; }
static uint64_t tri_area(const void *s) { const Tri *t = s; return t->b * t->h / 2; }
static void drop_nothing(void *s) { (void) s; }

static const ShapeVtable square_vtable = {drop_nothing, sizeof(Square), _Alignof(Square), square_area};
static const ShapeVtable rect_vtable = {drop_nothing, sizeof(Rect), _Alignof(Rect), rect_area};
static const ShapeVtable tri_vtable = {drop_nothing, sizeof(Tri), _Alignof(Tri), tri_area};

static void *alloc_or_abort(size_t size) {
  void *p = malloc(size);
  if (p == NULL) { abort(); }
  return p;
}

static uint64_t total(const DynShape *shapes, uint64_t n) {
  uint64_t sum = 0;
  for (uint64_t i = 0; i < n; ++i) { sum += shapes[i].vtable->area(shapes[i].data); }
  return sum;
}

int main(void) {
  uint64_t n = hide_u64(1024);
  uint64_t passes = hide_u64(100000);
  uint64_t seed = hide_u64(7);

  DynShape *shapes = alloc_or_abort(n * sizeof(DynShape));
  for (uint64_t i = 0; i < n; ++i) {
    uint64_t k = (i * seed + 3) % 3;
    uint64_t x = i % 7 + 1;
    if (k == 0) {
      Square *q = alloc_or_abort(sizeof(Square));
      *q = (Square) {x};
      shapes[i] = (DynShape) {q, &square_vtable};
    } else if (k == 1) {
      Rect *r = alloc_or_abort(sizeof(Rect));
      *r = (Rect) {x, x + 2};
      shapes[i] = (DynShape) {r, &rect_vtable};
    } else {
      Tri *t = alloc_or_abort(sizeof(Tri));
      *t = (Tri) {x + 1, x * 2};
      shapes[i] = (DynShape) {t, &tri_vtable};
    }
  }

  uint64_t acc = 0;
  for (uint64_t p = 0; p < passes; ++p) { acc += total(shapes, n); }
  printf("%llu\n", (unsigned long long) acc);

  /* Dropped as "Single" drops its value: through the vtable's destructor, then freed. */
  for (uint64_t i = 0; i < n; ++i) {
    shapes[i].vtable->drop(shapes[i].data);
    free(shapes[i].data);
  }
  free(shapes);
  return 0;
}
