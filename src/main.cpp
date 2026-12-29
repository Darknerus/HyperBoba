#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>
#include <cstdint>

struct Object {
    std::string name;
    int type = 0; // 0 cube, 1 sphere, 2 cylinder, 3 imported model
    Vector3 pos{0,0.5f,0};
    Vector3 rot{0,0,0};
    Vector3 scale{1,1,1};
    Color color{180,190,210,255};
    Model model{};
    Model primitiveModel{};
    bool imported = false;
};
struct Light {
    Vector3 pos{3,5,2};
    Vector3 direction{-0.4f,-1.0f,-0.3f};
    Color color{255,245,220,255};
    float energy=1.0f;
    bool sun=true;
};

static Color accent{70,145,235,255};
static Color panel{31,34,42,255};
static Color panel2{42,46,56,255};
static Color textC{232,235,242,255};
static Color muted{155,163,177,255};
static std::vector<Object> objects;
static std::vector<Light> lights;
static int selected=-1;
static int selectedLight=-1;
static bool draggingLight=false;
static Vector3 lightDragStart{};
static int themeHue=0;
static Camera3D camera{};
static float yaw=45, pitch=28, distanceCam=12;
static Vector3 target{0,0,0};
static Vector2 lastMouse{};
static bool draggingObject=false, cameraOrbit=false, cameraPan=false;
static Vector3 dragStart{}, objectStart{};
static int dragAxis=-1; // 0 x, 1 y, 2 z
static std::string status="Ready";
static char assetPath[512]="";
static char scenePath[512]="scene.hb";
static bool assetInputFocused=false;
static bool russian=true;
static bool showSettings=false;
static Font uiFont{};
static bool customFontLoaded=false;
static bool showLightControls=true;
static float moveSensitivity=0.0008f;
static RenderTexture2D renderTarget{};
static bool renderTargetReady=false;
static bool coordEdit=false, colorPickerOpen=false;
static int coordAxis=0;
static char coordBuffer[64]="0";
static float pickedHue=210.0f, pickedSat=0.8f, pickedValue=0.9f;
static bool textFieldActive=false;
static int colorTarget=-1;
static Shader shadowShader{};
static RenderTexture2D shadowMap{};
static Model floorModel{};
static bool shadowsReady=false;
static Matrix lightViewProj{};
static constexpr int SHADOW_RESOLUTION=2048;
static const char* SHADOW_VS=R"GLSL(#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
out vec3 fragPosition;
out vec2 fragTexCoord;
out vec3 fragNormal;
out vec4 fragColor;
void main(){
 fragPosition=vec3(matModel*vec4(vertexPosition,1.0));
 fragTexCoord=vertexTexCoord;
 fragNormal=normalize(vec3(matNormal*vec4(vertexNormal,1.0)));
 fragColor=vertexColor;
 gl_Position=mvp*vec4(vertexPosition,1.0);
}
)GLSL";
static const char* SHADOW_FS=R"GLSL(#version 330
in vec3 fragPosition;
in vec2 fragTexCoord;
in vec3 fragNormal;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;
uniform vec3 lightDir;
uniform vec4 lightColor;
uniform vec4 ambient;
uniform vec3 viewPos;
uniform mat4 lightVP;
uniform sampler2D shadowMap;
uniform int shadowMapResolution;
void main(){
 vec4 texelColor=texture(texture0,fragTexCoord);
 vec3 normal=normalize(fragNormal);
 vec3 l=normalize(-lightDir);
 float ndotl=max(dot(normal,l),0.0);
 vec3 lit=lightColor.rgb*ndotl;
 finalColor=texelColor*colDiffuse*fragColor*vec4(lit,1.0);
 vec4 lightSpace=lightVP*vec4(fragPosition,1.0);
 lightSpace.xyz/=lightSpace.w;
 lightSpace.xyz=(lightSpace.xyz+1.0)/2.0;
 vec2 uv=lightSpace.xy;
 float depth=lightSpace.z;
 float bias=max(0.00025*(1.0-dot(normal,l)),0.00004);
 float shadow=0.0;
 vec2 texel=vec2(1.0/float(shadowMapResolution));
 for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++){
   float closest=texture(shadowMap,uv+texel*vec2(x,y)).r;
   shadow += (depth-bias>closest)?1.0:0.0;
 }
 shadow/=9.0;
 finalColor.rgb=mix(finalColor.rgb,vec3(0.0),shadow);
 finalColor.rgb += texelColor.rgb*colDiffuse.rgb*fragColor.rgb*ambient.rgb;
 finalColor=pow(finalColor,vec4(1.0/2.2));
}
)GLSL";

static const char* tr(const char* en,const char* ru){ return russian ? ru : en; }
static void uiDrawText(const char* s,int x,int y,int size,Color c){
    if(customFontLoaded && uiFont.texture.id!=0){
        DrawTextEx(uiFont,s,{(float)x,(float)y},(float)size,1.0f,c);
    }else{
        DrawText(s,x,y,size,c);
    }
}
static void uiText(const char* s,int x,int y,int size,Color c){ uiDrawText(s,x,y,size,c); }
static Vector3 V(float x,float y,float z){return {x,y,z};}
static float clampf(float x,float a,float b){return std::max(a,std::min(b,x));}
static void updateCamera(){
    float yr=yaw*DEG2RAD, pr=pitch*DEG2RAD;
    camera.position={target.x+distanceCam*cosf(pr)*sinf(yr), target.y+distanceCam*sinf(pr), target.z+distanceCam*cosf(pr)*cosf(yr)};
    camera.target=target; camera.up={0,1,0}; camera.fovy=45; camera.projection=CAMERA_PERSPECTIVE;
}
static Model makePrimitiveModel(int type){
    Mesh mesh = type==0 ? GenMeshCube(1.0f,1.0f,1.0f) :
                type==1 ? GenMeshSphere(0.65f,20,24) : GenMeshCylinder(0.5f,1.0f,20);
    return LoadModelFromMesh(mesh);
}
static void addObject(int type){
    Object o; o.type=type; o.primitiveModel=makePrimitiveModel(type);
    o.name=(type==0?"Cube":type==1?"Sphere":"Cylinder")+std::to_string(objects.size()+1);
    o.pos={float(objects.size()%3)*1.5f, type==1?0.65f:0.5f, float(objects.size()/3)*1.5f};
    o.color=Color{uint8_t(150+(objects.size()*31)%80),uint8_t(165+(objects.size()*19)%70),uint8_t(195+(objects.size()*13)%55),255};
    objects.push_back(o); selected=int(objects.size())-1; status="Created "+o.name;
}
static void drawObject(Object& o, Shader shader={}){
    Model& m = o.imported ? o.model : o.primitiveModel;
    if(m.meshCount<=0) return;
    for(int i=0;i<m.materialCount;i++) m.materials[i].shader=shader;
    rlPushMatrix();
    rlTranslatef(o.pos.x,o.pos.y,o.pos.z);
    rlRotatef(o.rot.y,0,1,0);
    rlRotatef(o.rot.x,1,0,0);
    rlRotatef(o.rot.z,0,0,1);
    rlScalef(o.scale.x,o.scale.y,o.scale.z);
    DrawModel(m,{0,0,0},1.0f,o.color);
    rlPopMatrix();
}
static RenderTexture2D LoadDepthShadowmap(int width,int height){
    RenderTexture2D target{};
    target.id=rlLoadFramebuffer();
    target.texture.width=width; target.texture.height=height;
    if(target.id>0){
        rlEnableFramebuffer(target.id);
        target.depth.id=rlLoadTextureDepth(width,height,false);
        target.depth.width=width; target.depth.height=height;
        target.depth.format=19; target.depth.mipmaps=1;
        rlFramebufferAttach(target.id,target.depth.id,RL_ATTACHMENT_DEPTH,RL_ATTACHMENT_TEXTURE2D,0);
        bool ok=rlFramebufferComplete(target.id);
        rlDisableFramebuffer();
        if(!ok){rlUnloadFramebuffer(target.id);target={};}
    }
    return target;
}
static void renderShadowMap(){
    if(!shadowsReady || lights.empty()) return;
    Vector3 dir=Vector3Normalize(lights[0].sun ? lights[0].direction : Vector3Scale(lights[0].pos,-1.0f));
    if(Vector3Length(dir)<0.01f) dir={-0.4f,-1.0f,-0.3f};
    Camera3D lc{};
    lc.position=Vector3Scale(dir,-24.0f); lc.target={0,0,0}; lc.up={0,1,0};
    lc.projection=CAMERA_ORTHOGRAPHIC; lc.fovy=24.0f;
    BeginTextureMode(shadowMap);
    ClearBackground(WHITE);
    BeginMode3D(lc);
    Matrix lv=rlGetMatrixModelview(); Matrix lp=rlGetMatrixProjection();
    for(auto& o:objects) drawObject(o,Shader{});
    EndMode3D();
    EndTextureMode();
    lightViewProj=MatrixMultiply(lv,lp);
}
static BoundingBox boundsOf(const Object& o){
    Vector3 h={0.6f*o.scale.x,0.6f*o.scale.y,0.6f*o.scale.z};
    if(o.type==0) h={o.scale.x/2,o.scale.y/2,o.scale.z/2};
    return {{o.pos.x-h.x,o.pos.y-h.y,o.pos.z-h.z},{o.pos.x+h.x,o.pos.y+h.y,o.pos.z+h.z}};
}
static void adjustComponent(float& value,float delta,float lo=-1000.0f,float hi=1000.0f){value=clampf(value+delta,lo,hi);}
static void saveScene(){
    std::ofstream f(scenePath);
    if(!f){status="Could not save scene";return;}
    f<<"HYPERBOBA 1\n"<<objects.size()<<"\n"<<std::fixed<<std::setprecision(4);
    for(auto&o:objects) f<<std::quoted(o.name)<<" "<<o.type<<" "<<o.pos.x<<" "<<o.pos.y<<" "<<o.pos.z<<" "<<o.rot.x<<" "<<o.rot.y<<" "<<o.rot.z<<" "<<o.scale.x<<" "<<o.scale.y<<" "<<o.scale.z<<" "<<int(o.color.r)<<" "<<int(o.color.g)<<" "<<int(o.color.b)<<"\n";
    f<<lights.size()<<"\n";
    for(auto&l:lights) f<<l.sun<<" "<<l.pos.x<<" "<<l.pos.y<<" "<<l.pos.z<<" "<<l.direction.x<<" "<<l.direction.y<<" "<<l.direction.z<<" "<<l.energy<<"\n";
    status="Saved "+std::string(scenePath);
}
static void loadScene(){
    std::ifstream f(scenePath); std::string magic; int ver; size_t n;
    if(!(f>>magic>>ver)||magic!="HYPERBOBA"){status="Invalid .hb scene";return;}
    f>>n; std::vector<Object> fresh;
    for(size_t i=0;i<n;i++){Object o; int r,g,b; f>>std::quoted(o.name)>>o.type>>o.pos.x>>o.pos.y>>o.pos.z>>o.rot.x>>o.rot.y>>o.rot.z>>o.scale.x>>o.scale.y>>o.scale.z>>r>>g>>b; o.color={(unsigned char)r,(unsigned char)g,(unsigned char)b,255}; if(!o.imported)o.primitiveModel=makePrimitiveModel(o.type); fresh.push_back(o);}
    size_t nl=0; f>>nl; std::vector<Light> fl;
    for(size_t i=0;i<nl;i++){Light l; f>>l.sun>>l.pos.x>>l.pos.y>>l.pos.z>>l.direction.x>>l.direction.y>>l.direction.z>>l.energy; if(l.sun && Vector3Length(l.pos)<0.1f) l.pos=Vector3Scale(Vector3Normalize(l.direction),-3.0f); fl.push_back(l);}
    objects=std::move(fresh); lights=std::move(fl); selected=objects.empty()?-1:0; status="Loaded scene";
}
static void duplicateSelected(){
    if(selected<0||selected>=int(objects.size()))return;
    Object c=objects[selected]; c.name += " Copy"; c.pos.x+=0.8f; c.pos.z+=0.8f;
    if(c.imported) c.model=LoadModel(assetPath); else c.primitiveModel=makePrimitiveModel(c.type); // imported model is reloaded when duplicated
    objects.push_back(c); selected=int(objects.size())-1; status="Duplicated object";
}
static void deleteSelected(){
    if(selected<0||selected>=int(objects.size()))return;
    if(objects[selected].imported) UnloadModel(objects[selected].model); else if(objects[selected].primitiveModel.meshCount>0) UnloadModel(objects[selected].primitiveModel);
    objects.erase(objects.begin()+selected); selected=objects.empty()?-1:std::min(selected,int(objects.size())-1); status="Object deleted";
}
static void importAsset(){
    std::string p=assetPath;
    if(p.empty()){status="Enter an OBJ, GLB or GLTF path first";return;}
    Model m=LoadModel(p.c_str());
    if(m.meshCount<=0){status="Import failed: unsupported or invalid model";return;}
    Object o; o.name=GetFileName(p.c_str()); o.type=3; o.imported=true; o.model=m; o.pos={0,0,0}; o.scale={1,1,1};
    objects.push_back(o); selected=int(objects.size())-1; status="Imported "+o.name;
}
static void button(Rectangle r,const char* label,bool active=false){
    DrawRectangleRounded(r,0.15f,5,active?accent:panel2);
    int tw=MeasureText(label,16); uiDrawText(label,int(r.x+(r.width-tw)/2),int(r.y+8),16,textC);
}
static bool hit(Rectangle r,Vector2 p){return CheckCollisionPointRec(p,r);}
static void panelBox(Rectangle r,const char* title){
    DrawRectangleRec(r,panel); uiText(title,int(r.x+12),int(r.y+10),17,textC);
    DrawLine(int(r.x+10),int(r.y+35),int(r.x+r.width-10),int(r.y+35),Color{65,70,82,255});
}
static void labelValue(int x,int y,const char* label,float v){
    uiDrawText(label,x,y,14,muted); char b[64]; std::snprintf(b,sizeof(b),"%.2f",v); uiDrawText(b,x+95,y,14,textC);
}
int main(){
    SetConfigFlags(FLAG_WINDOW_RESIZABLE|FLAG_MSAA_4X_HINT);
    InitWindow(1280,800,"Hyper Boba 1.4.1 alpha");
    SetTargetFPS(60);
    static int glyphs[0x500-0x20];
    for(int i=0;i<(int)(sizeof(glyphs)/sizeof(glyphs[0]));++i) glyphs[i]=0x20+i;
#if defined(_WIN32)
    uiFont=LoadFontEx("C:/Windows/Fonts/arial.ttf",32,glyphs,(int)(sizeof(glyphs)/sizeof(glyphs[0])));
    customFontLoaded=uiFont.texture.id!=0;
#elif defined(__linux__)
    uiFont=LoadFontEx("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",32,glyphs,(int)(sizeof(glyphs)/sizeof(glyphs[0])));
    customFontLoaded=uiFont.texture.id!=0;
#endif
    renderTarget=LoadRenderTexture(1600,1000);
    renderTargetReady=renderTarget.texture.id!=0;
    shadowShader=LoadShaderFromMemory(SHADOW_VS,SHADOW_FS);
    if(shadowShader.id!=0){
        shadowShader.locs[SHADER_LOC_VECTOR_VIEW]=GetShaderLocation(shadowShader,"viewPos");
        shadowMap=LoadDepthShadowmap(SHADOW_RESOLUTION,SHADOW_RESOLUTION);
        floorModel=LoadModelFromMesh(GenMeshPlane(100.0f,100.0f,1,1));
        shadowsReady=shadowMap.id>0 && floorModel.meshCount>0;
    }
    camera={0}; updateCamera();
    lights.push_back(Light{});
    addObject(0);
    while(!WindowShouldClose()){
        int W=GetScreenWidth(), H=GetScreenHeight();
        Rectangle left{0,48,205,float(H-76)}, right{float(W-250),48,250,float(H-76)};
        Rectangle view{205,48,float(W-455),float(H-76)};
        Vector2 mp=GetMousePosition();
        bool inView=hit(view,mp) && !coordEdit && !colorPickerOpen;
        updateCamera();

        if(assetInputFocused){
            int ch=GetCharPressed();
            while(ch>0){size_t n=std::strlen(assetPath);if(n<500){assetPath[n]=(char)ch;assetPath[n+1]=0;}ch=GetCharPressed();}
            if(IsKeyPressed(KEY_BACKSPACE)){size_t n=std::strlen(assetPath);if(n>0)assetPath[n-1]=0;}
            if(IsKeyPressed(KEY_ENTER))assetInputFocused=false;
        }
        if(IsKeyPressed(KEY_ESCAPE)) showSettings=false;
        if(IsKeyPressed(KEY_LEFT_CONTROL)&&IsKeyPressed(KEY_D)) duplicateSelected();
        if(IsKeyPressed(KEY_DELETE)) deleteSelected();
        if(IsKeyPressed(KEY_F)&&selected>=0){target=objects[selected].pos;distanceCam=7;}
        if(IsKeyDown(KEY_LEFT_CONTROL)&&IsKeyPressed(KEY_S))saveScene();
        if(IsKeyDown(KEY_LEFT_CONTROL)&&IsKeyPressed(KEY_O))loadScene();
        if(IsKeyPressed(KEY_F12))status="Use Render button to export the scene without UI";
        if(IsKeyPressed(KEY_X))dragAxis=0;
        if(IsKeyPressed(KEY_Y))dragAxis=1;
        if(IsKeyPressed(KEY_Z))dragAxis=2;
        if(IsKeyReleased(KEY_X)||IsKeyReleased(KEY_Y)||IsKeyReleased(KEY_Z))dragAxis=-1;

        if(inView && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)){cameraOrbit=true;lastMouse=mp;}
        if(IsMouseButtonReleased(MOUSE_BUTTON_RIGHT))cameraOrbit=false;
        if(cameraOrbit&&IsMouseButtonDown(MOUSE_BUTTON_RIGHT)){Vector2 d=Vector2Subtract(mp,lastMouse);yaw-=d.x*0.35f;pitch=clampf(pitch+d.y*0.3f,-80,80);lastMouse=mp;}
        if(inView&&IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)){cameraPan=true;lastMouse=mp;}
        if(IsMouseButtonReleased(MOUSE_BUTTON_MIDDLE))cameraPan=false;
        if(cameraPan&&IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)){Vector2 d=Vector2Subtract(mp,lastMouse);Vector3 rightv=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(camera.target,camera.position),camera.up));Vector3 upv=Vector3Normalize(Vector3CrossProduct(rightv,Vector3Subtract(camera.target,camera.position)));target=Vector3Add(target,Vector3Add(Vector3Scale(rightv,-d.x*moveSensitivity*distanceCam),Vector3Scale(upv,d.y*moveSensitivity*distanceCam)));lastMouse=mp;}
        if(inView){float wheel=GetMouseWheelMove();distanceCam=clampf(distanceCam-wheel,2.5f,60);}
        if(inView&&IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){
            Ray ray=GetMouseRay(mp,camera); int found=-1; float best=1e9f;
            selectedLight=-1; draggingLight=false;
            for(int li=0;li<int(lights.size());++li){
                Vector3 center=lights[li].sun?lights[li].pos:lights[li].pos;
                RayCollision lc=GetRayCollisionSphere(ray,center,0.28f);
                if(lc.hit&&lc.distance<best){best=lc.distance;selectedLight=li;}
            }
            if(selectedLight>=0){selected=-1;draggingLight=true;lightDragStart=lights[selectedLight].pos;lastMouse=mp;}
            else {
                for(int i=0;i<int(objects.size());i++){RayCollision c=GetRayCollisionBox(ray,boundsOf(objects[i]));if(c.hit&&c.distance<best){best=c.distance;found=i;}}
                selected=found;
                if(found>=0){draggingObject=true;dragStart=GetMouseRay(mp,camera).position;objectStart=objects[found].pos;lastMouse=mp;}
            }
        }
        if(IsMouseButtonReleased(MOUSE_BUTTON_LEFT)){draggingObject=false;draggingLight=false;}
        if(draggingObject&&selected>=0&&IsMouseButtonDown(MOUSE_BUTTON_LEFT)&&inView){
            Vector2 d=Vector2Subtract(mp,lastMouse);
            Vector3 rightv=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(camera.target,camera.position),camera.up));
            Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
            Vector3 move=Vector3Add(Vector3Scale(rightv,d.x*moveSensitivity*distanceCam),Vector3Scale(Vector3CrossProduct(rightv,forward),-d.y*moveSensitivity*distanceCam));
            if(dragAxis==0) move={d.x*moveSensitivity*distanceCam,0,0};
            else if(dragAxis==1) move={0,-d.y*moveSensitivity*distanceCam,0};
            else if(dragAxis==2) move={0,0,-d.y*moveSensitivity*distanceCam};
            objects[selected].pos=Vector3Add(objects[selected].pos,move);lastMouse=mp;
        }
        if(draggingLight&&selectedLight>=0&&selectedLight<int(lights.size())&&IsMouseButtonDown(MOUSE_BUTTON_LEFT)&&inView){
            Vector2 d=Vector2Subtract(mp,lastMouse);
            Vector3 rightv=Vector3Normalize(Vector3CrossProduct(Vector3Subtract(camera.target,camera.position),camera.up));
            Vector3 forward=Vector3Normalize(Vector3Subtract(camera.target,camera.position));
            Vector3 move=Vector3Add(Vector3Scale(rightv,d.x*moveSensitivity*distanceCam),Vector3Scale(Vector3CrossProduct(rightv,forward),-d.y*moveSensitivity*distanceCam));
            lights[selectedLight].pos=Vector3Add(lights[selectedLight].pos,move);
            if(lights[selectedLight].sun){
                Vector3 away=Vector3Normalize(lights[selectedLight].pos);
                lights[selectedLight].direction=Vector3Scale(away,-1.0f);
            }
            lastMouse=mp;
        }

        // Select objects directly from the Scene list (not only from the viewport).
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hit(left,mp)){
            for(int i=0;i<int(objects.size()) && i<24;i++){
                Rectangle item{left.x+8,left.y+66+i*29,left.width-16,25};
                if(hit(item,mp)){selected=i; draggingObject=false; break;}
            }
        }
        renderShadowMap();
        BeginDrawing(); ClearBackground(Color{20,22,28,255});
        DrawRectangle(0,0,W,48,panel);
        uiText("HYPER BOBA",16,13,20,textC); uiDrawText("1.4.1 HOTFIX",145,17,13,accent);
        button({260,8,74,32},"Cube"); button({340,8,74,32},"Sphere"); button({420,8,84,32},"Cylinder");
        button({512,8,76,32},"Save"); button({594,8,76,32},"Open"); button({676,8,82,32},"Render"); button({764,8,100,32},tr("Settings","Настройки"));
        uiDrawText("Ctrl+D duplicate  |  X/Y/Z axis lock  |  F frame",W-420,17,13,muted);

        BeginScissorMode((int)view.x,(int)view.y,(int)view.width,(int)view.height);
        BeginMode3D(camera);
        if(shadowsReady && !lights.empty()){
            Vector3 dir=Vector3Normalize(lights[0].sun ? lights[0].direction : Vector3Scale(lights[0].pos,-1.0f));
            Vector4 lc=ColorNormalize(lights[0].color);
            SetShaderValue(shadowShader,GetShaderLocation(shadowShader,"lightDir"),&dir,SHADER_UNIFORM_VEC3);
            SetShaderValue(shadowShader,GetShaderLocation(shadowShader,"lightColor"),&lc,SHADER_UNIFORM_VEC4);
            float amb[4]={0.28f,0.28f,0.30f,1.0f};
            SetShaderValue(shadowShader,GetShaderLocation(shadowShader,"ambient"),amb,SHADER_UNIFORM_VEC4);
            SetShaderValueMatrix(shadowShader,GetShaderLocation(shadowShader,"lightVP"),lightViewProj);
            int res=SHADOW_RESOLUTION;
            SetShaderValue(shadowShader,GetShaderLocation(shadowShader,"shadowMapResolution"),&res,SHADER_UNIFORM_INT);
            Vector3 camPos=camera.position;
            SetShaderValue(shadowShader,shadowShader.locs[SHADER_LOC_VECTOR_VIEW],&camPos,SHADER_UNIFORM_VEC3);
            floorModel.materials[0].shader=shadowShader;
            rlEnableShader(shadowShader.id);
            int slot=10; rlActiveTextureSlot(slot); rlEnableTexture(shadowMap.depth.id);
            rlSetUniform(GetShaderLocation(shadowShader,"shadowMap"),&slot,SHADER_UNIFORM_INT,1);
            DrawModel(floorModel,{0,-0.015f,0},1.0f,Color{38,42,50,255});
            for(int i=0;i<int(objects.size());i++){drawObject(objects[i],shadowShader);if(i==selected){BoundingBox b=boundsOf(objects[i]);DrawBoundingBox(b,accent);}}
            rlDisableShader(); rlActiveTextureSlot(0);
        }else{
            DrawPlane({0,0,0},{100,100},Color{38,42,50,255});
            for(int i=0;i<int(objects.size());i++)drawObject(objects[i]);
        }
        for(int i=-20;i<=20;i++){DrawLine3D({(float)i,0,-20},{(float)i,0,20},Color{57,62,72,255});DrawLine3D({-20,0,(float)i},{20,0,(float)i},Color{57,62,72,255});}
        DrawLine3D({0,0,0},{3,0,0},RED);DrawLine3D({0,0,0},{0,3,0},GREEN);DrawLine3D({0,0,0},{0,0,3},BLUE);
        for(auto& l:lights){if(l.sun){DrawSphere(l.pos,0.20f,l.color);DrawLine3D(l.pos,{0,0,0},l.color);}else DrawSphere(l.pos,0.18f,l.color);}
        EndMode3D();
        EndScissorMode();

        panelBox(left,tr("Scene","Сцена"));
        uiText(tr("OBJECTS","ОБЪЕКТЫ"),left.x+12,left.y+46,11,muted);
        for(int i=0;i<int(objects.size())&&i<10;i++){Rectangle r{left.x+8,left.y+66+i*25,left.width-16,22};bool a=i==selected;if(a)DrawRectangleRec(r,Color{55,75,105,255});uiDrawText(objects[i].name.c_str(),int(r.x+8),int(r.y+4),13,a?textC:muted);}
        uiText(tr("LIGHTS","ИСТОЧНИКИ СВЕТА"),left.x+12,left.y+335,11,muted);
        for(int i=0;i<int(lights.size())&&i<8;i++){Rectangle lr{left.x+8,left.y+355+i*24,left.width-16,21};bool a=i==selectedLight;if(a)DrawRectangleRec(lr,Color{75,67,42,255});uiDrawText(lights[i].sun?tr("Sun","Солнце"):tr("Point light","Точечный свет"),int(lr.x+8),int(lr.y+4),12,a?textC:muted);}
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit(left,mp)){
            for(int i=0;i<int(objects.size())&&i<10;i++){Rectangle r{left.x+8,left.y+66+i*25,left.width-16,22};if(hit(r,mp)){selected=i;selectedLight=-1;draggingObject=false;draggingLight=false;}}
            for(int i=0;i<int(lights.size())&&i<8;i++){Rectangle lr{left.x+8,left.y+355+i*24,left.width-16,21};if(hit(lr,mp)){selectedLight=i;selected=-1;draggingObject=false;draggingLight=false;}}
        }
        button({left.x+10.0f,(float)H-76.0f,88.0f,28.0f},"Delete"); button({left.x+108.0f,(float)H-76.0f,86.0f,28.0f},"Duplicate");

        panelBox(right,tr("Properties","Свойства"));
        if(selected>=0){
            Object&o=objects[selected]; uiDrawText(o.name.c_str(),int(right.x+14),int(right.y+48),16,accent);
            labelValue(int(right.x+14),int(right.y+82),tr("Position X (click value)","Позиция X (нажми значение)"),o.pos.x);
            labelValue(int(right.x+14),int(right.y+104),tr("Position Y (click value)","Позиция Y (нажми значение)"),o.pos.y);
            labelValue(int(right.x+14),int(right.y+126),tr("Position Z (click value)","Позиция Z (нажми значение)"),o.pos.z);
            labelValue(int(right.x+14),int(right.y+160),"Scale X",o.scale.x);
            labelValue(int(right.x+14),int(right.y+182),"Scale Y",o.scale.y);
            labelValue(int(right.x+14),int(right.y+204),"Scale Z",o.scale.z);
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && selected>=0){
                for(int a=0;a<3;a++) if(hit({right.x+105,right.y+78+a*22,125,20},mp)){
                    coordAxis=a; float v=a==0?o.pos.x:(a==1?o.pos.y:o.pos.z);
                    std::snprintf(coordBuffer,sizeof(coordBuffer),"%.3f",v); coordEdit=true;
                }
            }
            const float step=IsKeyDown(KEY_LEFT_SHIFT)?0.1f:0.01f;
            const Rectangle controls[6]={{right.x+180,right.y+78,25,20},{right.x+210,right.y+78,25,20},{right.x+180,right.y+100,25,20},{right.x+210,right.y+100,25,20},{right.x+180,right.y+122,25,20},{right.x+210,right.y+122,25,20}};
            for(int k=0;k<6;k++){button(controls[k],(k%2)==0?"-":"+");}
            const Rectangle scales[6]={{right.x+180,right.y+156,25,20},{right.x+210,right.y+156,25,20},{right.x+180,right.y+178,25,20},{right.x+210,right.y+178,25,20},{right.x+180,right.y+200,25,20},{right.x+210,right.y+200,25,20}};
            for(int k=0;k<6;k++)button(scales[k],(k%2)==0?"-":"+");
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){
                float* pvals[3]={&o.pos.x,&o.pos.y,&o.pos.z};float* svals[3]={&o.scale.x,&o.scale.y,&o.scale.z};
                for(int k=0;k<6;k++){if(hit(controls[k],mp))adjustComponent(*pvals[k/2],(k%2)?step:-step);if(hit(scales[k],mp))adjustComponent(*svals[k/2],(k%2)?step:-step,0.01f,100.0f);}
            }
        }else uiDrawText("No selection",int(right.x+14),int(right.y+50),14,muted);
        DrawLine(int(right.x+12),right.y+235,int(right.x+right.width-12),right.y+235,Color{65,70,82,255});
        uiText(tr("CAMERA","КАМЕРА"),int(right.x+14),int(right.y+250),16,textC);
        labelValue(int(right.x+14),int(right.y+280),"Distance",distanceCam);
        labelValue(int(right.x+14),int(right.y+302),"Azimuth",yaw);
        labelValue(int(right.x+14),int(right.y+324),"Elevation",pitch);
        button({right.x+14,right.y+340,30,22},"-");
        button({right.x+50,right.y+340,30,22},"+");
        button({right.x+92,right.y+340,64,22},tr("Reset","Сброс"));
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){
            if(hit({right.x+14,right.y+340,30,22},mp))distanceCam=clampf(distanceCam+1,2.5f,60);
            if(hit({right.x+50,right.y+340,30,22},mp))distanceCam=clampf(distanceCam-1,2.5f,60);
            if(hit({right.x+92,right.y+340,64,22},mp)){yaw=45;pitch=28;distanceCam=12;target={0,0,0};}
        }
        uiText(tr("LIGHTING","ОСВЕЩЕНИЕ"),int(right.x+14),int(right.y+365),16,textC);
        uiText(tr("Sun energy","Энергия солнца"),int(right.x+14),int(right.y+390),13,muted);
        if(!lights.empty()){
            char b[64]; std::snprintf(b,sizeof(b),"%.2f",lights[0].energy);
            uiDrawText(b,int(right.x+14),int(right.y+411),14,textC);
            button({right.x+92,right.y+405,30,25},"-");
            button({right.x+128,right.y+405,30,25},"+");
            button({right.x+164,right.y+405,65,25},tr("Add light","+ Свет"));
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+92,right.y+405,30,25},mp))lights[0].energy=clampf(lights[0].energy-0.1f,0,5);
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+128,right.y+405,30,25},mp))lights[0].energy=clampf(lights[0].energy+0.1f,0,5);
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+164,right.y+405,65,25},mp)){Light l;l.sun=false;l.pos={2,3,2};lights.push_back(l);}
        }
        if(selectedLight>=0&&selectedLight<int(lights.size())){
            Light& sl=lights[selectedLight];
            uiText(tr("SELECTED LIGHT","ВЫБРАННЫЙ СВЕТ"),int(right.x+14),int(right.y+435),13,accent);
            labelValue(int(right.x+14),int(right.y+455),"Light X",sl.pos.x);
            labelValue(int(right.x+14),int(right.y+475),"Light Y",sl.pos.y);
            labelValue(int(right.x+14),int(right.y+495),"Light Z",sl.pos.z);
            for(int k=0;k<3;k++){
                Rectangle minus{right.x+180,right.y+451+k*20,24,18};
                Rectangle plus{right.x+209,right.y+451+k*20,24,18};
                button(minus,"-");button(plus,"+");
                if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){float* v=k==0?&sl.pos.x:(k==1?&sl.pos.y:&sl.pos.z);if(hit(minus,mp))*v-=0.1f;if(hit(plus,mp))*v+=0.1f;}
            }
            button({right.x+14,right.y+516,95,22},tr("Delete light","Удалить свет"));
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+14,right.y+516,95,22},mp)){lights.erase(lights.begin()+selectedLight);selectedLight=-1;}
        }
        uiText(tr("Object color","Цвет объекта"),int(right.x+14),int(right.y+545),13,muted);
        button({right.x+14,right.y+565,130,25},tr("Open color palette","Открыть палитру"),colorPickerOpen);
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+14,right.y+565,130,25},mp)&&selected>=0){
            colorTarget=selected; Color c=objects[colorTarget].color; Vector3 hsv=ColorToHSV(c); pickedHue=hsv.x; pickedSat=hsv.y; pickedValue=hsv.z; colorPickerOpen=true;
        }
        if(colorPickerOpen){
            Rectangle dlg{float(W/2-170),float(H/2-150),340,300};
            DrawRectangleRec(dlg,panel); DrawRectangleLinesEx(dlg,2,accent);
            uiText(tr("Color palette","Палитра цветов"),(int)dlg.x+14,(int)dlg.y+12,18,textC);
            Rectangle grid{dlg.x+14,dlg.y+48,220,190};
            for(int yy=0;yy<19;yy++) for(int xx=0;xx<22;xx++){
                Color cc=ColorFromHSV(xx/21.0f*360.0f,1.0f-yy/18.0f, pickedValue);
                DrawRectangle((int)grid.x+xx*10,(int)grid.y+yy*10,10,10,cc);
            }
            DrawRectangleLinesEx(grid,1,textC);
            Rectangle valBar{dlg.x+250,dlg.y+48,28,190};
            for(int yy=0;yy<190;yy++) DrawRectangle((int)valBar.x,(int)valBar.y+yy,28,1,ColorFromHSV(pickedHue,pickedSat,1.0f-yy/189.0f));
            DrawRectangleLinesEx(valBar,1,textC);
            button({dlg.x+14,dlg.y+250,90,30},tr("Apply","Применить"));
            button({dlg.x+112,dlg.y+250,90,30},tr("Cancel","Отмена"));
            DrawRectangle( dlg.x+215,dlg.y+252,34,26,ColorFromHSV(pickedHue,pickedSat,pickedValue));
            if(IsMouseButtonDown(MOUSE_BUTTON_LEFT)&&hit(grid,mp)){
                pickedHue=clampf((mp.x-grid.x)/grid.width,0,1)*360.0f;
                pickedSat=1.0f-clampf((mp.y-grid.y)/grid.height,0,1);
                if(colorTarget>=0 && colorTarget<int(objects.size())) objects[colorTarget].color=ColorFromHSV(pickedHue,pickedSat,pickedValue);
            }
            if(IsMouseButtonDown(MOUSE_BUTTON_LEFT)&&hit(valBar,mp)){
                pickedValue=1.0f-clampf((mp.y-valBar.y)/valBar.height,0,1);
                if(colorTarget>=0 && colorTarget<int(objects.size())) objects[colorTarget].color=ColorFromHSV(pickedHue,pickedSat,pickedValue);
            }
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({dlg.x+14,dlg.y+250,90,30},mp)&&colorTarget>=0&&colorTarget<int(objects.size())){objects[colorTarget].color=ColorFromHSV(pickedHue,pickedSat,pickedValue);colorPickerOpen=false;colorTarget=-1;}
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({dlg.x+112,dlg.y+250,90,30},mp)){colorPickerOpen=false;colorTarget=-1;}
        }
        uiText(tr("THEME","ТЕМА"),int(right.x+14),int(right.y+620),16,textC);
        button({right.x+14,right.y+642,65,26},"Blue",themeHue==0);button({right.x+85,right.y+642,65,26},"Green",themeHue==1);button({right.x+156,right.y+642,65,26},"Pink",themeHue==2);
        uiText(tr("ASSET LIBRARY","БИБЛИОТЕКА АССЕТОВ"),int(right.x+14),int(right.y+665),16,textC);
        uiDrawText("OBJ / GLTF / GLB path:",int(right.x+14),int(right.y+685),12,muted);
        DrawRectangleLines(int(right.x+14),int(right.y+693),right.width-28,28,muted);
        uiDrawText(assetPath,int(right.x+20),int(right.y+710),12,textC);
        button({right.x+14,right.y+715,105,24},"Import model");
        

        if(coordEdit){
            Rectangle dlg{float(W/2-170),float(H/2-75),340,150};
            DrawRectangleRec(dlg,panel); DrawRectangleLinesEx(dlg,2,accent);
            uiText(tr("Enter coordinate","Введите координату"),(int)dlg.x+16,(int)dlg.y+16,18,textC);
            DrawRectangleLinesEx({dlg.x+16,dlg.y+55,dlg.width-32,34},1,accent);
            uiDrawText(coordBuffer,(int)dlg.x+24,(int)dlg.y+63,18,textC);
            button({dlg.x+16,dlg.y+105,90,28},tr("Apply","Применить"));
            button({dlg.x+116,dlg.y+105,90,28},tr("Cancel","Отмена"));
            int ch=GetCharPressed(); while(ch>0){size_t n=std::strlen(coordBuffer);if(n<60 && ((ch>='0'&&ch<='9')||ch=='-'||ch=='.')){coordBuffer[n]=(char)ch;coordBuffer[n+1]=0;}ch=GetCharPressed();}
            if(IsKeyPressed(KEY_BACKSPACE)){size_t n=std::strlen(coordBuffer);if(n)coordBuffer[n-1]=0;}
            if(IsKeyPressed(KEY_ENTER)|| (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({dlg.x+16,dlg.y+105,90,28},mp))){
                char* e=nullptr;float v=std::strtof(coordBuffer,&e);if(e!=coordBuffer&&selected>=0){if(coordAxis==0)objects[selected].pos.x=v;else if(coordAxis==1)objects[selected].pos.y=v;else objects[selected].pos.z=v;}coordEdit=false;
            }
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({dlg.x+116,dlg.y+105,90,28},mp))coordEdit=false;
        }
        if(showSettings){
            Rectangle dlg{float(W/2-210),float(H/2-145),420,290};
            DrawRectangleRec(dlg,panel); DrawRectangleLinesEx(dlg,2,accent);
            uiText(tr("Settings","Настройки"),(int)dlg.x+18,(int)dlg.y+16,20,textC);
            uiText(tr("Language","Язык"),(int)dlg.x+18,(int)dlg.y+58,15,muted);
            button({dlg.x+18,dlg.y+84,90,30},"Русский",russian);
            button({dlg.x+116,dlg.y+84,90,30},"English",!russian);
            uiText(tr("Move sensitivity","Чувствительность перемещения"),(int)dlg.x+18,(int)dlg.y+132,14,muted);
            button({dlg.x+18,dlg.y+158,36,28},"-");
            button({dlg.x+60,dlg.y+158,36,28},"+");
            char sens[64];std::snprintf(sens,sizeof(sens),"%.4f",moveSensitivity);
            uiDrawText(sens,(int)dlg.x+110,(int)dlg.y+164,14,textC);
            button({dlg.x+dlg.width-100,dlg.y+dlg.height-44,82,28},tr("Close","Закрыть"));
            if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)){
                if(hit({dlg.x+18,dlg.y+84,90,30},mp))russian=true;
                if(hit({dlg.x+116,dlg.y+84,90,30},mp))russian=false;
                if(hit({dlg.x+18,dlg.y+158,36,28},mp))moveSensitivity=clampf(moveSensitivity-0.0005f,0.0005f,0.02f);
                if(hit({dlg.x+60,dlg.y+158,36,28},mp))moveSensitivity=clampf(moveSensitivity+0.0005f,0.0005f,0.02f);
                if(hit({dlg.x+dlg.width-100,dlg.y+dlg.height-44,82,28},mp))showSettings=false;
            }
        }
        DrawRectangle(0,H-28,W,28,panel);uiDrawText(status.c_str(),12,H-21,12,muted);
        uiDrawText("What's New: C++20 core • viewport • selection • transforms • duplicate • scene I/O",260,H-21,11,muted);

        // UI hit targets
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&mp.y<44){
            if(mp.x>=260&&mp.x<334)addObject(0);
            else if(mp.x<414&&mp.x>=340)addObject(1);
            else if(mp.x<504&&mp.x>=420)addObject(2);
            else if(mp.x>=512&&mp.x<590)saveScene();
            else if(mp.x>=594&&mp.x<670)loadScene();
            else if(mp.x>=764&&mp.x<864){showSettings=!showSettings;}
            else if(mp.x>=676&&mp.x<758){
                if(renderTargetReady){
                    BeginTextureMode(renderTarget);
                    ClearBackground(Color{28,30,36,255});
                    BeginMode3D(camera);
                    DrawPlane({0,0,0},{100,100},Color{38,42,50,255});
                    for(int gi=-20;gi<=20;gi++){
                        DrawLine3D({(float)gi,0,-20},{(float)gi,0,20},Color{57,62,72,255});
                        DrawLine3D({-20,0,(float)gi},{20,0,(float)gi},Color{57,62,72,255});
                    }
                    for(auto& obj:objects)drawObject(obj,Shader{});
                    EndMode3D();
                    EndTextureMode();
                    Image im=LoadImageFromTexture(renderTarget.texture);
                    ImageFlipVertical(&im);
                    ExportImage(im,"HyberBoba_Render.png");
                    UnloadImage(im);
                    status="Scene render saved: HyberBoba_Render.png";
                }else status="Render target unavailable";
            }
        }
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({left.x+10.0f,(float)H-76.0f,88.0f,28.0f},mp))deleteSelected();
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({left.x+108.0f,(float)H-76.0f,86.0f,28.0f},mp))duplicateSelected();
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+14,right.y+642,65,26},mp)){themeHue=0;accent={70,145,235,255};panel={31,34,42,255};panel2={42,46,56,255};}
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+85,right.y+642,65,26},mp)){themeHue=1;accent={75,190,125,255};panel={25,39,34,255};panel2={39,58,49,255};}
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+156,right.y+642,65,26},mp)){themeHue=2;accent={215,105,170,255};panel={42,30,39,255};panel2={59,42,55,255};}
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+14,right.y+715,105,24},mp))importAsset();
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&hit({right.x+14,right.y+693,right.width-28,28},mp))assetInputFocused=true;
        if(IsMouseButtonPressed(MOUSE_BUTTON_LEFT)&&!hit({right.x+14,right.y+693,right.width-28,28},mp))assetInputFocused=false;
        if(assetInputFocused)DrawRectangleLines(int(right.x+12),int(right.y+701),right.width-24,32,accent);
        EndDrawing();
    }
    for(auto&o:objects){if(o.imported)UnloadModel(o.model);else if(o.primitiveModel.meshCount>0)UnloadModel(o.primitiveModel);}
    if(renderTargetReady)UnloadRenderTexture(renderTarget);
    if(shadowsReady){UnloadModel(floorModel);UnloadShader(shadowShader);rlUnloadFramebuffer(shadowMap.id);}
    if(customFontLoaded)UnloadFont(uiFont);
    CloseWindow(); return 0;
}
