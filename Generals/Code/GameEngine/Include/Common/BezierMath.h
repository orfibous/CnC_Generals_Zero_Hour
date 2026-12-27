// Scalar Bezier math, retaining the original row-vector product order.
#pragma once
struct BezierVector4 {
    float x,y,z,w;
    BezierVector4() = default;
    BezierVector4(float a,float b,float c,float d):x(a),y(b),z(c),w(d) {}
};
struct BezierMatrix4 {
    float m[4][4];
    BezierMatrix4(float a,float b,float c,float d,float e,float f,float g,float h,float i,float j,float k,float l,float n,float o,float p,float q):m{{a,b,c,d},{e,f,g,h},{i,j,k,l},{n,o,p,q}} {}
};
inline void BezierTransform(BezierVector4 *out,const BezierVector4 *v,const BezierMatrix4 *m) {
    const float a[4]={v->x,v->y,v->z,v->w}; float b[4];
    for(int col=0;col<4;++col) b[col]=a[0]*m->m[0][col]+a[1]*m->m[1][col]+a[2]*m->m[2][col]+a[3]*m->m[3][col];
    *out=BezierVector4(b[0],b[1],b[2],b[3]);
}
inline float BezierDot(const BezierVector4 *a,const BezierVector4 *b) { return a->x*b->x+a->y*b->y+a->z*b->z+a->w*b->w; }
