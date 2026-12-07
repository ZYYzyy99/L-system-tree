#include "TreeGeometry.h"
#include <algorithm>
#include <cmath>

namespace {
constexpr float pi=3.14159265358979323846f;
glm::vec3 projectedRef(glm::vec3 ref,const glm::vec3& axis) {
    ref-=axis*glm::dot(ref,axis);
    if(glm::length(ref)<1e-5f) {
        ref=std::fabs(axis.y)<0.9f ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
        ref-=axis*glm::dot(ref,axis);
    }
    return glm::normalize(ref);
}
void addJoint(TreeGeometry& mesh,const glm::vec3& center,float radius,
              const glm::vec3& axis,const glm::vec3& ref,float texV) {
    constexpr int rings=6,sides=12;
    const uint32_t start=static_cast<uint32_t>(mesh.vertices.size());
    const glm::vec3 bin=glm::normalize(glm::cross(axis,ref));
    mesh.vertices.push_back({center+axis*radius,axis,{0.5f,texV+radius}});
    for(int ring=1;ring<rings;++ring) {
        const float phi=pi*ring/rings;
        for(int j=0;j<=sides;++j) {
            const float theta=2*pi*j/sides;
            const glm::vec3 n=axis*std::cos(phi)+std::sin(phi)*(ref*std::cos(theta)-bin*std::sin(theta));
            mesh.vertices.push_back({center+n*radius,n,{1.0f-static_cast<float>(j)/sides,texV+radius*std::cos(phi)}});
        }
    }
    const uint32_t bottom=static_cast<uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back({center-axis*radius,-axis,{0.5f,texV-radius}});
    for(int j=0;j<sides;++j) {
        mesh.indices.insert(mesh.indices.end(),{start,start+2u+j,start+1u+j});
        const uint32_t last=start+1+(rings-2)*(sides+1)+j;
        mesh.indices.insert(mesh.indices.end(),{bottom,last,last+1});
    }
    for(int ring=0;ring<rings-2;++ring) for(int j=0;j<sides;++j) {
        const uint32_t a=start+1+ring*(sides+1)+j,b=a+sides+1;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
    }
}
} // namespace

TreeGeometry buildBranchGeometry(const std::vector<Segment>& branches,float rootFlare) {
    TreeGeometry mesh;
    const size_t count=branches.size();
    std::vector<std::vector<int>> children(count);
    std::vector<int> continuation(count,-1);
    std::vector<glm::vec3> direction(count),endRef(count),endAxis(count);
    std::vector<float> length(count),slope(count);
    for(size_t i=0;i<count;++i) {
        length[i]=glm::length(branches[i].b-branches[i].a);
        direction[i]=(branches[i].b-branches[i].a)/length[i];
        slope[i]=(branches[i].r1-branches[i].r0)/length[i];
        if(branches[i].parent>=0) children[branches[i].parent].push_back(static_cast<int>(i));
    }
    for(size_t i=0;i<count;++i) for(int child:children[i])
        if(branches[child].depth==branches[i].depth) { continuation[i]=child; break; }
    for(size_t i=0;i<count;++i) {
        const auto& s=branches[i];
        const int parent=s.parent,next=continuation[i];
        const bool sameAxis=parent>=0 && continuation[parent]==static_cast<int>(i);
        glm::vec3 startAxis=direction[i];
        if(sameAxis) startAxis=endAxis[parent];
        else if(parent>=0) startAxis=glm::normalize(direction[i]*0.75f+direction[parent]*0.25f);
        const glm::vec3 finishAxis=next>=0 ? glm::normalize(direction[i]+direction[next]) : direction[i];
        const float startSlope=sameAxis ? (slope[parent]+slope[i])*0.5f : slope[i];
        const float finishSlope=next>=0 ? (slope[i]+slope[next])*0.5f : slope[i];
        glm::vec3 ref=projectedRef(sameAxis ? endRef[parent] : s.ref,startAxis);
        const int sides=s.depth==0 ? 20 : (s.depth==1 ? 12 : (s.depth==2 ? 10 : 8));
        const int spans=length[i]>0.60f ? 5 : 3;
        const uint32_t base=static_cast<uint32_t>(mesh.vertices.size());
        for(int ring=0;ring<=spans;++ring) {
            const float t=static_cast<float>(ring)/spans,t2=t*t,t3=t2*t;
            const glm::vec3 m0=startAxis*length[i],m1=finishAxis*length[i];
            const glm::vec3 center=(2*t3-3*t2+1)*s.a+(t3-2*t2+t)*m0+(-2*t3+3*t2)*s.b+(t3-t2)*m1;
            const glm::vec3 derivative=(6*t2-6*t)*s.a+(3*t2-4*t+1)*m0+(-6*t2+6*t)*s.b+(3*t2-2*t)*m1;
            const glm::vec3 axis=glm::normalize(derivative);
            ref=projectedRef(ref,axis);
            const glm::vec3 bin=glm::normalize(glm::cross(axis,ref));
            const float flare=parent<0 ? s.r0*rootFlare : 0.0f;
            const float radius=s.r0*(1-t)+s.r1*t+flare*(1-t)*(1-t)*(1-t);
            const float normalSlope=(ring==0 ? startSlope : (ring==spans ? finishSlope : slope[i]))-
                                    3*flare*(1-t)*(1-t)/glm::length(derivative);
            for(int j=0;j<=sides;++j) {
                const float u=static_cast<float>(j)/sides;
                const glm::vec3 radial=std::cos(2*pi*u)*ref+std::sin(2*pi*u)*bin;
                mesh.vertices.push_back({center+radial*radius,glm::normalize(radial-axis*normalSlope),{u,s.v0*(1-t)+s.v1*t}});
            }
            if(ring==spans) { endRef[i]=ref; endAxis[i]=axis; }
        }
        for(int ring=0;ring<spans;++ring) for(int j=0;j<sides;++j) {
            const uint32_t a=base+ring*(sides+1)+j,b=a+sides+1;
            mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
        }
        // 根部和枝梢封口；连续主轴不再逐段补球。
        for(int end=0;end<2;++end) {
            if((end==0 && parent>=0)||(end==1 && !children[i].empty())) continue;
            const uint32_t centerIndex=static_cast<uint32_t>(mesh.vertices.size());
            const glm::vec3 axis=end ? finishAxis : -startAxis;
            mesh.vertices.push_back({end ? s.b : s.a,axis,{0.5f,0.5f}});
            const uint32_t capStart=static_cast<uint32_t>(mesh.vertices.size());
            for(int j=0;j<=sides;++j) {
                Vertex v=mesh.vertices[base+(end ? spans*(sides+1) : 0)+j];
                v.normal=axis; mesh.vertices.push_back(v);
            }
            for(int j=0;j<sides;++j) {
                if(end) mesh.indices.insert(mesh.indices.end(),{centerIndex,capStart+j,capStart+j+1});
                else mesh.indices.insert(mesh.indices.end(),{centerIndex,capStart+j+1,capStart+j});
            }
        }
        if(children[i].size()>1) addJoint(mesh,s.b,s.r1*1.001f,endAxis[i],endRef[i],s.v1);
    }
    return mesh;
}

TreeGeometry buildCurvedLeafGeometry() {
    TreeGeometry mesh;
    constexpr int rows=4,columns=4;
    for(int y=0;y<=rows;++y) for(int x=0;x<=columns;++x) {
        const float u=static_cast<float>(x)/columns,v=static_cast<float>(y)/rows,px=u-0.5f;
        const float z=0.14f*std::sin(pi*v)-0.18f*px*px;
        const glm::vec3 normal=glm::normalize(glm::vec3(0.36f*px,-0.14f*pi*std::cos(pi*v),1));
        mesh.vertices.push_back({{px,v,z},normal,{u,v}});
    }
    for(int y=0;y<rows;++y) for(int x=0;x<columns;++x) {
        const uint32_t a=y*(columns+1)+x,b=a+columns+1;
        mesh.indices.insert(mesh.indices.end(),{a,a+1,b,a+1,b+1,b});
    }
    return mesh;
}
