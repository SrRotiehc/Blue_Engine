#pragma once
// A contiguous run preserves submission order. Use only one material per
// instance so a multi-part model never reorders overlapping surfaces.
struct Instance {
    ClipMatrix clip;
    float rows[3][4],normal[3][3],rgb[3];
};
std::vector<Instance> instanceData;
constexpr std::size_t batchLimit=4096;

void attribute(GLuint location,GLint count,GLsizei stride,std::size_t offset) {
    gl.EnableVertexAttribArray(location);
    gl.VertexAttribPointer(location,count,GL_FLOAT,GL_FALSE,stride,
                           reinterpret_cast<const void*>(offset));
    gl.VertexAttribDivisor(location,1);
}
void uploadInstances(Mesh& mesh) {
    gl.BindVertexArray(mesh.vao);
    gl.BindBuffer(GL_ARRAY_BUFFER,modelStream);
    gl.BufferData(GL_ARRAY_BUFFER,GLsizeiptr(instanceData.size()*sizeof(Instance)),
                  instanceData.data(),GL_STREAM_DRAW);
    if (!mesh.instanced) {
        for (unsigned i=0;i<4;++i)
            attribute(5+i,4,sizeof(Instance),offsetof(Instance,clip)+i*4*sizeof(float));
        for (unsigned i=0;i<3;++i) {
            attribute(9+i,4,sizeof(Instance),offsetof(Instance,rows)+i*4*sizeof(float));
            attribute(12+i,3,sizeof(Instance),offsetof(Instance,normal)+i*3*sizeof(float));
        }
        attribute(15,3,sizeof(Instance),offsetof(Instance,rgb));
        mesh.instanced=true;
    }
    gl.BindBuffer(GL_ARRAY_BUFFER,0);
}
bool compatible(const Model_set& a,const Model_set& b,bool light) {
    if (a.mesh!=b.mesh || b.transparent || a.skin!=b.skin || b.material->batches.size()!=1) return false;
    if (!light && (a.lit!=b.lit || a.receiveShadow!=b.receiveShadow)) return false;
    const auto& x=a.material->batches.front();
    const auto& y=b.material->batches.front();
    return x.texture==y.texture && x.normalMap==y.normalMap && x.color[3]==y.color[3];
}
void queueInstance(const Submission& item,bool light) {
    const auto& m=item.model;
    const auto& batch=m.material->batches.front();
    auto& dst=instanceData.emplace_back();
    dst.clip=light?item.lightClip:item.cameraClip;
    for (int i=0;i<3;++i) {
        for (int j=0;j<4;++j) dst.rows[i][j]=float(item.transform.m[4*j+i]);
        for (int j=0;j<3;++j) dst.normal[i][j]=float(item.normal.m[4*i+j]);
        dst.rgb[i]=float(item.shade[i]*batch.color[i]*m.color[i]/255);
    }
}
