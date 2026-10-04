#pragma once
#include <array>
#include <cmath>
#include <stdexcept>

namespace zanvk
{
using Matrix = std::array<float, 16>;
inline Matrix IdentityMatrix() { Matrix m{}; for (int i=0;i<4;++i) m[i*5]=1; return m; }
inline Matrix MultiplyMatrix(const Matrix &a, const Matrix &b)
{
    Matrix result{};
    for(int c=0;c<4;++c) for(int r=0;r<4;++r) for(int k=0;k<4;++k) result[c*4+r]+=a[k*4+r]*b[c*4+k];
    return result;
}
inline Matrix InverseMatrix(const Matrix &m)
{
    double a[4][8]{};
    for(int r=0;r<4;++r) for(int c=0;c<4;++c) { a[r][c]=m[c*4+r];a[r][c+4]=r==c; }
    for(int c=0;c<4;++c)
    {
        int pivot=c;for(int r=c+1;r<4;++r) if(std::abs(a[r][c])>std::abs(a[pivot][c])) pivot=r;
        if(std::abs(a[pivot][c])<1e-30) throw std::runtime_error("Singular scene matrix");
        for(int k=0;k<8;++k) std::swap(a[c][k],a[pivot][k]);
        const double divisor=a[c][c];for(int k=0;k<8;++k) a[c][k]/=divisor;
        for(int r=0;r<4;++r) if(r!=c) { const double factor=a[r][c];for(int k=0;k<8;++k) a[r][k]-=factor*a[c][k]; }
    }
    Matrix result;for(int r=0;r<4;++r) for(int c=0;c<4;++c) result[c*4+r]=static_cast<float>(a[r][c+4]);
    return result;
}
inline Matrix TransposeMatrix(const Matrix &m)
{
    Matrix result;for(int r=0;r<4;++r) for(int c=0;c<4;++c) result[c*4+r]=m[r*4+c];return result;
}
}
