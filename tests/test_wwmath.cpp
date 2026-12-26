#include "wwmath.h"
#include "vector2.h"
#include "vector3.h"
#include "vector4.h"
#include "matrix3.h"
#include "matrix3d.h"
#include "matrix4.h"
#ifdef CNC_BASE_GENERALS
using Matrix4x4 = Matrix4;
using Matrix3x3 = Matrix3;
#endif
#include "quat.h"
#include "vp.h"
#include "colmath.h"
#include "colmathinlines.h"
#include "aabox.h"
#include "obbox.h"
#include "sphere.h"
#include "lineseg.h"
#include "plane.h"
#include "frustum.h"
#include "tri.h"
#include "aabtreecull.h"
#include "gridcull.h"
#include "curve.h"
#include "catmullromspline.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include "mempool.h"

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); std::abort(); } } while (false)
static bool near(float a, float b, float eps=0.0001f) { return std::fabs(a-b) < eps; }
static bool near(const Vector3 &a, const Vector3 &b, float eps=0.0001f) { return (a-b).Length() < eps; }
static_assert(sizeof(Vector3)==12 && sizeof(Vector4)==16 && sizeof(uint32)==4);
static_assert(sizeof(decltype(WWMath::Float_To_Long(1.0f)))==4);

static void scalar_math() {
    WWMath::Init();
    for (float v : {-1000.9f,-2.5f,-1.0f,-0.5f,-0.0f,0.0f,0.5f,1.0f,2.5f,1000.9f}) {
        CHECK(WWMath::Fast_To_Int_Truncate(v)==static_cast<int>(v));
        CHECK(WWMath::Fast_To_Int_Floor(v)==static_cast<int>(std::floor(v)));
        CHECK(WWMath::Fast_To_Int_Ceil(v)==static_cast<int>(std::ceil(v)));
    }
    CHECK(WWMath::Float_To_Long(2.5f)==2 && WWMath::Float_To_Long(3.5)==4);
    CHECK(WWMath::Float_To_Int_Chop(std::numeric_limits<float>::infinity())==INT32_MIN);
    CHECK(WWMath::Float_To_Int_Floor(std::numeric_limits<float>::quiet_NaN())==INT32_MIN);
    CHECK(WWMath::Float_To_Int_Chop(std::numeric_limits<float>::denorm_min())==0);
    CHECK(WWMath::Is_Valid_Float(1.0f) && WWMath::Is_Valid_Double(1.0));
    CHECK(!WWMath::Is_Valid_Float(std::numeric_limits<float>::infinity()));
    CHECK(!WWMath::Is_Valid_Double(std::numeric_limits<double>::quiet_NaN()));
    CHECK(WWMath::Fast_Is_Float_Positive(0.0f) && !WWMath::Fast_Is_Float_Positive(-0.0f));
#ifndef CNC_BASE_GENERALS
    CHECK(WWMath::Float_As_Int(1.0f)==0x3f800000);
    CHECK(!WWMath::Is_Power_Of_2(0) && WWMath::Is_Power_Of_2(1024));
#endif
    for (int i=-1000; i<=1000; ++i) {
        float a=i*0.013f;
        CHECK(near(WWMath::Fast_Sin(a),std::sin(a),0.00002f));
        CHECK(near(WWMath::Fast_Cos(a),std::cos(a),0.00002f));
        float v=i*0.001f;
        CHECK(near(WWMath::Fast_Asin(v),std::asin(v),0.0001f));
        CHECK(near(WWMath::Fast_Acos(v),std::acos(v),0.0001f));
    }
    for (float v : {0.01f,0.5f,1.0f,4.0f,1000.0f}) CHECK(near(WWMath::Fast_Inv_Sqrt(v),1.0f/std::sqrt(v)));
}

static void vectors_matrices() {
    Vector2 v2(3,4); CHECK(near(v2.Length(),5)); v2.Normalize(); CHECK(near(v2.Length(),1));
    Vector3 v3(2,3,6); CHECK(near(v3.Length(),7));
    Vector4 v4(1,2,2,4); CHECK(near(v4.Length(),5));
    Matrix3x3 r(Vector3(0,0,1),WWMATH_PI/2);
    CHECK(near(r*Vector3(1,0,0),Vector3(0,1,0)));
    CHECK(near((r.Inverse()*r)*v3,v3));
    r[0][1] += 0.0005f; r.Re_Orthogonalize(); CHECK(r.Is_Orthogonal());
    Matrix3D a(true); a.Translate(4,-2,7); a.Rotate_Z(0.5f); a.Scale(2,3,4);
    Matrix3D inverse; a.Get_Inverse(inverse);
    Vector3 transformed; a.mulVector3(v3,transformed); inverse.mulVector3(transformed,transformed);
    CHECK(near(transformed,v3));
    Matrix3D product; Matrix3D::Multiply(a,inverse,&product);
    product.mulVector3(v3,transformed); CHECK(near(transformed,v3));
    // The destination may alias either operand.
    Matrix3D alias=a; Matrix3D::Multiply(alias,inverse,&alias); alias.mulVector3(v3,transformed); CHECK(near(transformed,v3));
    alias=inverse; Matrix3D::Multiply(a,alias,&alias); alias.mulVector3(v3,transformed); CHECK(near(transformed,v3));
    Matrix4x4 m(a), unit=m*m.Inverse(); Vector4 out=unit*v4;
    for (int i=0;i<4;++i) CHECK(near(out[i],v4[i]));
    // Force partial pivoting instead of a diagonal-only inverse.
    Matrix4x4 pivot(true); pivot[0]=Vector4(0,1,0,0); pivot[1]=Vector4(1,0,0,0);
    out=(pivot*pivot.Inverse())*v4; for(int i=0;i<4;++i) CHECK(near(out[i],v4[i]));
    Quaternion q(Vector3(0,0,1),WWMATH_PI/2), half;
    Slerp(half,Quaternion(true),q,0.5f);
    CHECK(near(half.Rotate_Vector(Vector3(1,0,0)),Vector3(WWMATH_OOSQRT2,WWMATH_OOSQRT2,0)));
    Matrix3D qm; Build_Matrix3D(q,qm); Quaternion back=Build_Quaternion(qm);
    CHECK(near(back.Rotate_Vector(v3),q.Rotate_Vector(v3)));
    Fast_Slerp(half,Quaternion(true),q,0.5f); CHECK(near(half.Length(),1,0.001f));
}

static void vector_processor() {
    Vector3 src[]={{1,2,3},{-4,5,6},{7,-8,9}}, dst[3];
    Matrix3D a(true); a.Translate(2,3,4);
    VectorProcessorClass::Transform(dst,src,a,3);
    for(int i=0;i<3;++i) CHECK(near(dst[i],src[i]+Vector3(2,3,4)));
    VectorProcessorClass::Transform(dst,dst,a,3);
    for(int i=0;i<3;++i) CHECK(near(dst[i],src[i]+Vector3(4,6,8)));
    VectorProcessorClass::Copy(dst,src,3); CHECK(dst[1]==src[1]);
    unsigned indices[]={2,0,1}; VectorProcessorClass::CopyIndexed(dst,src,indices,3); CHECK(dst[0]==src[2]);
    VectorProcessorClass::Normalize(dst,3); for(auto &v:dst) CHECK(near(v.Length(),1));
    float dots[3]; VectorProcessorClass::DotProduct(dots,Vector3(1,0,0),src,3); CHECK(dots[1]==-4);
    VectorProcessorClass::MulAdd(dots,2,1,3); CHECK(dots[1]==-7);
    Vector4 colors[]={{-1,0.5f,2,3},{2,3,-4,0}}, clamped[2];
    VectorProcessorClass::Clamp(clamped,colors,0,1,2); CHECK(clamped[0]==Vector4(0,0.5f,1,1));
    Vector3 lo,hi; VectorProcessorClass::MinMax(src,lo,hi,3);
    CHECK(lo==Vector3(-4,-8,3) && hi==Vector3(7,5,9));
    VectorProcessorClass::Clear(dst,3); CHECK(dst[2]==Vector3(0,0,0));
    VectorProcessorClass::Transform(dst,nullptr,a,0);
}

static void collisions() {
    using C=CollisionMath;
    AABoxClass box(Vector3(0,0,0),Vector3(1,1,1));
    OBBoxClass ob(Vector3(0,0,0),Vector3(1,1,1),Matrix3x3(Vector3(0,0,1),0.3f));
    SphereClass sphere(Vector3(0,0,0),1);
    CHECK(C::Overlap_Test(box,Vector3(0,0,0))==C::INSIDE);
    CHECK(C::Overlap_Test(box,Vector3(3,0,0))==C::OUTSIDE);
    CHECK(C::Overlap_Test(sphere,Vector3(0,0,0))==C::INSIDE);
    CHECK(C::Overlap_Test(ob,Vector3(0,0,0))==C::INSIDE);
    CHECK(C::Intersection_Test(box,ob));
    PlaneClass plane(Vector3(0,0,1),0);
    CHECK(C::Overlap_Test(plane,Vector3(0,0,2))==C::FRONT);
    CHECK(C::Overlap_Test(plane,box)==C::BOTH);
    LineSegClass ray(Vector3(0,0,3),Vector3(0,0,-3));
    CastResultStruct hit; CHECK(C::Collide(ray,box,&hit)); CHECK(near(hit.Fraction,1.0f/3));
    hit=CastResultStruct(); CHECK(C::Collide(ray,ob,&hit)); CHECK(near(hit.Fraction,1.0f/3));
    hit=CastResultStruct(); CHECK(C::Collide(ray,sphere,&hit)); CHECK(near(hit.Fraction,1.0f/3));
    hit=CastResultStruct(); CHECK(C::Collide(ray,plane,&hit)); CHECK(near(hit.Fraction,0.5f));
    Vector3 vertices[]={{-2,-2,0},{2,-2,0},{0,2,0}}, normal(0,0,1);
    TriClass tri; tri.N=&normal; for(int i=0;i<3;++i) tri.V[i]=&vertices[i];
    hit=CastResultStruct(); CHECK(C::Collide(ray,tri,&hit)); CHECK(near(hit.Fraction,0.5f));
    CHECK(C::Intersection_Test(box,tri)); CHECK(C::Intersection_Test(ob,tri));
    FrustumClass frustum; frustum.Init(Matrix3D(true),Vector2(-1,-1),Vector2(1,1),1,10);
    CHECK(C::Overlap_Test(frustum,Vector3(0,0,-5))==C::INSIDE);
    CHECK(C::Overlap_Test(frustum,Vector3(0,0,5))==C::OUTSIDE);
    CHECK(C::Overlap_Test(frustum,AABoxClass(Vector3(0,0,-5),Vector3(0.1f,0.1f,0.1f)))==C::INSIDE);
}

template<class System> static void query_culling(System &sys) {
    auto *inside=NEW_REF(CullableClass,()); auto *outside=NEW_REF(CullableClass,());
    inside->Set_Cull_Box(AABoxClass(Vector3(0,0,-5),Vector3(0.1f,0.1f,0.1f)));
    outside->Set_Cull_Box(AABoxClass(Vector3(20,20,20),Vector3(0.1f,0.1f,0.1f)));
    sys.Add_Object(inside); sys.Add_Object(outside);
    if constexpr (std::is_base_of_v<AABTreeCullSystemClass,System>) sys.Re_Partition();
    sys.Collect_Objects(AABoxClass(Vector3(0,0,-5),Vector3(1,1,1)));
    auto *found=sys.Get_First_Collected_Object(); CHECK(found==inside);
    CHECK(sys.Get_Next_Collected_Object(inside)==nullptr); sys.Reset_Collection();
    FrustumClass frustum; frustum.Init(Matrix3D(true),Vector2(-1,-1),Vector2(1,1),1,10);
    sys.Collect_Objects(frustum); found=sys.Get_First_Collected_Object(); CHECK(found==inside);
    CHECK(sys.Get_Next_Collected_Object(inside)==nullptr); sys.Reset_Collection();
    sys.Remove_Object(inside); sys.Remove_Object(outside); inside->Release_Ref(); outside->Release_Ref();
}
static void pool_alignment() {
    struct alignas(32) Entry { uintptr_t marker=0; unsigned char padding[24]{}; };
    ObjectPoolClass<Entry,4> pool;
    std::array<Entry*,17> entries;
    for (size_t i=0;i<entries.size();++i) {
        entries[i]=pool.Allocate_Object();
        CHECK(reinterpret_cast<uintptr_t>(entries[i])%alignof(Entry)==0); entries[i]->marker=i;
    }
    for (size_t i=0;i<entries.size();++i) { CHECK(entries[i]->marker==i); pool.Free_Object(entries[i]); }
}
static void curves_culling() {
    TypedAABTreeCullSystemClass<CullableClass> tree; query_culling(tree);
    TypedGridCullSystemClass<CullableClass> grid;
    grid.Re_Partition(Vector3(-32,-32,-32),Vector3(32,32,32),2); query_culling(grid);
    LinearCurve3DClass linear; CatmullRomSpline3DClass spline;
    for(int i=0;i<4;++i) { Vector3 p(i,2*i,0); linear.Add_Key(p,i); spline.Add_Key(p,i); }
    Vector3 p; linear.Evaluate(1.5f,&p); CHECK(near(p,Vector3(1.5f,3,0)));
    spline.Update_Tangents(); spline.Evaluate(1.5f,&p); CHECK(near(p,Vector3(1.5f,3,0)));
}
int main() {
    scalar_math(); vectors_matrices(); vector_processor(); collisions(); curves_culling(); pool_alignment();
    WWMath::Shutdown(); WWMath::Init(); CHECK(near(WWMath::Fast_Sin(WWMATH_PI/2),1)); WWMath::Shutdown();
    std::puts("WWMath tests passed");
}
