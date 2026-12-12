#include "TreeGeometry.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool value,const char* message) { if(!value) throw std::runtime_error(message); }
bool finite(glm::vec3 p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z); }
void checkMesh(const TreeGeometry& mesh) {
    require(mesh.indices.size()%3==0,"invalid triangle index count");
    for(const auto& v:mesh.vertices) {
        require(finite(v.position)&&finite(v.normal),"invalid mesh values");
        require(std::fabs(glm::length(v.normal)-1.0f)<1e-4f,"normal is not normalized");
        require(std::isfinite(v.uv.x)&&std::isfinite(v.uv.y),"invalid UV");
    }
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        for(int j=0;j<3;++j) require(mesh.indices[i+j]<mesh.vertices.size(),"index outside vertex buffer");
        const auto& a=mesh.vertices[mesh.indices[i]];
        const auto& b=mesh.vertices[mesh.indices[i+1]];
        const auto& c=mesh.vertices[mesh.indices[i+2]];
        const auto normal=glm::cross(b.position-a.position,c.position-a.position);
        require(glm::dot(normal,normal)>1e-20f,"degenerate triangle");
        require(glm::dot(normal,a.normal+b.normal+c.normal)>-1e-10f,"inverted triangle");
    }
}
int main() {
    checkMesh(buildCurvedLeafGeometry());
    require(buildBranchGeometry({},0.65f).vertices.empty(),"empty tree handling");
    for (bool cherry : {false, true})
    for(unsigned seed:{1234u,42u,2026u,0u,99u}) for(int iterations:{3,6,8}) {
        LSystem lsys; LSystemParams p; p.seed=seed; p.iterations=iterations;
        p.sakura = cherry;
        p.distributedLeaves=false; const auto before=lsys.generate(p);
        p.distributedLeaves=true; const auto after=lsys.generate(p), repeat=lsys.generate(p);
        require(before.branches.size()==after.branches.size(),"foliage changed topology");
        for(size_t i=0;i<after.branches.size();++i) {
            const auto& a=before.branches[i]; const auto& b=after.branches[i];
            require(a.a==b.a&&a.b==b.b&&a.ref==b.ref&&a.r0==b.r0&&a.r1==b.r1,"foliage changed skeleton");
            require(b.parent<static_cast<int>(i),"invalid parent ordering");
            if(b.parent>=0) require(b.a==after.branches[b.parent].b,"disconnected branch");
        }
        require(!after.leaves.empty()&&after.leaves.size()<=120000,"invalid leaf count");
        require(after.leaves.size()==repeat.leaves.size(),"nonrepeatable foliage count");
        for(size_t i=0;i<after.leaves.size();++i) {
            const auto& leaf=after.leaves[i];
            require(finite(leaf.position)&&finite(leaf.normal)&&finite(leaf.tangent),"invalid leaf values");
            require(std::fabs(glm::dot(leaf.normal,leaf.tangent))<1e-4f,"invalid leaf basis");
            require(leaf.position==repeat.leaves[i].position&&leaf.rotation==repeat.leaves[i].rotation,"nonrepeatable foliage");
        }
        const auto geometry=buildBranchGeometry(after.branches,p.rootFlare);
        checkMesh(geometry);
        if(iterations==6) std::cout<<"seed="<<seed<<" branches="<<after.branches.size()<<" leaves="<<after.leaves.size()
                                  <<" trunk vertices="<<geometry.vertices.size()<<" triangles="<<geometry.indices.size()/3<<'\n';
        p.leavesPerMeter=20; const auto low=lsys.generate(p);
        p.leavesPerMeter=100; const auto high=lsys.generate(p);
        require(high.leaves.size()>=low.leaves.size(),"density control reversed");
        checkMesh(buildBranchGeometry(after.branches,0.0f));
        checkMesh(buildBranchGeometry(after.branches,1.20f));
    }
    std::cout<<"PASS: foliage invariance, connectivity, deterministic leaves, density controls; indices, normals, winding, nondegenerate triangles, root flare extremes.\n";
}
