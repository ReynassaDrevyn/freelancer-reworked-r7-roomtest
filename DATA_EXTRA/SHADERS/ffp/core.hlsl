// Classic fixed-function emulation. Constants mirror RP11/FixedFunction.h.
struct Stage { uint4 color, alpha, coord; };
struct Light { float4 positionType, directionRange, diffuse, specular, ambient, attenuation, spot; };
cbuffer DrawConstants : register(b0) {
 row_major float4x4 World, View, Projection, NormalView;
 row_major float4x4 Bones[256], TextureMatrix[2];
 float4 Viewport, MaterialDiffuse, MaterialAmbient, MaterialSpecular, MaterialEmissive;
 float4 MaterialParams, GlobalAmbient, FogColor, FogParams, TextureFactor;
 uint4 Sources, Options, Blend, AlphaTest;
 Stage Stages[2]; Light Lights[64];
};
struct Input {
 float4 position:POSITION;
#if HAS_NORMAL
 float3 normal:NORMAL;
#endif
#if WEIGHTS
#if WEIGHTS == 1
 float weights:BLENDWEIGHT;
#elif WEIGHTS == 2
 float2 weights:BLENDWEIGHT;
#elif WEIGHTS == 3
 float3 weights:BLENDWEIGHT;
#else
 float4 weights:BLENDWEIGHT;
#endif
#endif
#if HAS_INDICES
 uint4 indices:BLENDINDICES;
#endif
#if HAS_DIFFUSE
 float4 diffuse:COLOR0;
#endif
#if HAS_SPECULAR
 float4 specular:COLOR1;
#endif
#if TEXCOUNT > 0
 float4 uv0:TEXCOORD0;
#endif
#if TEXCOUNT > 1
 float4 uv1:TEXCOORD1;
#endif
};
struct Varying {
 float4 position:SV_Position;
 float4 color:COLOR0; float4 specular:COLOR1;
 float4 uv0:TEXCOORD0;float4 uv1:TEXCOORD1;
 float fog:TEXCOORD2; float eyeDepth:TEXCOORD3;
};
float3 SafeNormal(float3 n) {return n*rsqrt(max(dot(n,n),1e-20));}
float4 MaterialSource(uint source,float4 material,float4 diffuse,float4 specular) {
 if(MaterialParams.w==0)return material;
#if HAS_DIFFUSE
 if(source==1)return diffuse;
#endif
#if HAS_SPECULAR
 if(source==2)return specular;
#endif
 return material;
}
float FogFactor(uint mode,float distance) {
 if(mode==1)return saturate(exp(-FogParams.z*distance));
 if(mode==2){float d=FogParams.z*distance;return saturate(exp(-d*d));}
 if(mode==3)return saturate((FogParams.y-distance)/max(FogParams.y-FogParams.x,1e-20));
 return 1;
}
float4 Coordinates(uint stage,Input v,float3 position,float3 normal) {
 uint index=Stages[stage].coord.x;uint generation=index>>16;
 float4 uv=float4(0,0,0,1);
#if TEXCOUNT > 0
 if((index&65535)==0)uv=v.uv0;
#endif
#if TEXCOUNT > 1
 if((index&65535)==1)uv=v.uv1;
#endif
 if(generation==1)uv=float4(normal,1);
 if(generation==2)uv=float4(position,1);
 if(generation==3)uv=float4(reflect(SafeNormal(position),SafeNormal(normal)),1);
 if(Stages[stage].coord.y!=0)uv=mul(uv,TextureMatrix[stage]);
 return uv;
}
Varying VSMain(Input v) {
 Varying o=(Varying)0;
 float4 diffuse=1,specular=0;
#if HAS_DIFFUSE
 diffuse=v.diffuse.bgra;
#endif
#if HAS_SPECULAR
 specular=v.specular.bgra;
#endif
 float3 normal=float3(0,0,0);
#if HAS_NORMAL
 normal=v.normal;
#endif
 float4 eye;
#if TRANSFORMED
 float w=1.0/v.position.w;
 o.position=float4(((v.position.x-Viewport.x+.5)*2/Viewport.z-1)*w,
                   (1-(v.position.y-Viewport.y+.5)*2/Viewport.w)*w,v.position.z*w,w);
 eye=float4(0,0,w,1);
#else
 float4 world;
#if SKINNING && WEIGHTS
 float weights[5]={0,0,0,0,0};
#if WEIGHTS == 1
 weights[0]=v.weights;
#else
 [unroll]for(uint j=0;j<WEIGHTS;++j)weights[j]=v.weights[j];
#endif
 float total=0;[unroll]for(uint j=0;j<WEIGHTS;++j)total+=weights[j];
 weights[WEIGHTS]=1-total;
 world=0;float3 blendedNormal=0;
 [unroll]for(uint j=0;j<=WEIGHTS;++j) {
  uint bone=j;
#if HAS_INDICES
  if(Blend.y!=0)bone=v.indices[min(j,3)];
#endif
  world+=mul(float4(v.position.xyz,1),Bones[bone])*weights[j];
  blendedNormal+=mul(float4(normal,0),Bones[bone]).xyz*weights[j];
 }
 normal=mul(float4(blendedNormal,0),View).xyz;
#else
 world=mul(float4(v.position.xyz,1),World);
 normal=mul(float4(normal,0),NormalView).xyz;
#endif
 eye=mul(world,View);
 o.position=mul(eye,Projection);
 o.position.xy+=float2(1/Viewport.z,-1/Viewport.w)*o.position.w;
#endif
 if(MaterialParams.z!=0)normal=SafeNormal(normal);
#if LIGHTING
 float4 md=MaterialSource(Sources.x,MaterialDiffuse,diffuse,specular);
 float4 ma=MaterialSource(Sources.y,MaterialAmbient,diffuse,specular);
 float4 ms=MaterialSource(Sources.z,MaterialSpecular,diffuse,specular);
 float4 me=MaterialSource(Sources.w,MaterialEmissive,diffuse,specular);
 float3 lit=me.rgb+ma.rgb*GlobalAmbient.rgb,shine=0;
 [loop]for(uint i=0;i<Options.x;++i) {
  Light l=Lights[i];float3 direction=-SafeNormal(l.directionRange.xyz);float attenuation=1;
  if(l.positionType.w!=3) {
   float3 delta=l.positionType.xyz-eye.xyz;float distance=length(delta);
   direction=delta/max(distance,1e-10);
   attenuation=distance>l.directionRange.w?0:1/max(dot(l.attenuation.xyz,float3(1,distance,distance*distance)),1e-20);
   if(l.positionType.w==2) {
    float rho=dot(-direction,SafeNormal(l.directionRange.xyz));
    float spot=rho>=l.spot.x?1:(rho<=l.spot.y?0:pow(saturate((rho-l.spot.y)/max(l.spot.x-l.spot.y,1e-20)),l.attenuation.w));
    attenuation*=spot;
   }
  }
  float ndl=max(dot(normal,direction),0);
  lit+=attenuation*(ma.rgb*l.ambient.rgb+md.rgb*l.diffuse.rgb*ndl);
  if(Options.y!=0 && ndl>0) {
   float3 viewer=MaterialParams.y!=0?SafeNormal(-eye.xyz):float3(0,0,-1);
   float3 halfway=SafeNormal(direction+viewer);
   shine+=attenuation*ms.rgb*l.specular.rgb*pow(max(dot(normal,halfway),0),MaterialParams.x);
  }
 }
 diffuse=float4(saturate(lit),md.a);specular=float4(saturate(shine),specular.a);
#endif
 o.color=diffuse;o.specular=specular;
 o.uv0=Coordinates(0,v,eye.xyz,normal);o.uv1=Coordinates(1,v,eye.xyz,normal);
 o.eyeDepth=eye.z;
#if FOG
#if TRANSFORMED
 o.fog=specular.a;
#else
 o.fog=Options.z!=0?FogFactor(Options.z,FogParams.w!=0?length(eye.xyz):eye.z):specular.a;
#endif
#else
 o.fog=1;
#endif
 return o;
}
#if CUBE0
 TextureCube Image0:register(t0);
#else
 Texture2D Image0:register(t0);
#endif
#if CUBE1
 TextureCube Image1:register(t1);
#else
 Texture2D Image1:register(t1);
#endif
SamplerState Sampler0:register(s0);SamplerState Sampler1:register(s1);
float4 Arg(uint arg,float4 current,float4 diffuse,float4 tex,float4 specular) {
 float4 v=diffuse;
 switch(arg&15){case 1:v=current;break;case 2:v=tex;break;case 3:v=TextureFactor;break;case 4:v=specular;break;}
 if(arg&32)v=v.aaaa;if(arg&16)v=1-v;return v;
}
float4 Op(uint op,float4 a,float4 b,float4 current,float4 diffuse,float4 tex) {
 switch(op) {
 case 1:return current;case 2:return a;case 3:return b;case 4:return a*b;
 case 5:return saturate(2*a*b);case 6:return saturate(4*a*b);case 7:return saturate(a+b);
 case 8:return saturate(a+b-.5);case 9:return saturate(2*(a+b-.5));case 10:return a-b;
 case 11:return a+b-a*b;case 12:return lerp(b,a,diffuse.a);case 13:return lerp(b,a,tex.a);
 case 14:return lerp(b,a,TextureFactor.a);case 15:return a+b*(1-tex.a);case 16:return lerp(b,a,current.a);
 default:return current;
 }
}
float4 Combine(uint stage,float4 current,float4 diffuse,float4 tex,float4 specular) {
 Stage s=Stages[stage];
 if(s.color.x==1)return current;
 float4 c=Op(s.color.x,Arg(s.color.y,current,diffuse,tex,specular),Arg(s.color.z,current,diffuse,tex,specular),current,diffuse,tex);
 c.a=Op(s.alpha.x,Arg(s.alpha.y,current,diffuse,tex,specular),Arg(s.alpha.z,current,diffuse,tex,specular),current,diffuse,tex).a;
 return saturate(c);
}
float4 ProjectUv(float4 uv,uint flags) {
 if(flags&256) {uint count=flags&15;float q=count==2?uv.y:(count==3?uv.z:uv.w);uv/=abs(q)>1e-20?q:1;}
 return uv;
}
float4 PSMain(Varying v):SV_Target {
 float4 uv=ProjectUv(v.uv0,Stages[0].coord.y),t=1;
#if CUBE0
 if(Stages[0].coord.z)t=Image0.Sample(Sampler0,uv.xyz);
#else
 if(Stages[0].coord.z)t=Image0.Sample(Sampler0,uv.xy);
#endif
 float4 c=Combine(0,v.color,v.color,t,v.specular);
#if STAGE1
 uv=ProjectUv(v.uv1,Stages[1].coord.y);t=1;
#if CUBE1
 if(Stages[1].coord.z)t=Image1.Sample(Sampler1,uv.xyz);
#else
 if(Stages[1].coord.z)t=Image1.Sample(Sampler1,uv.xy);
#endif
 c=Combine(1,c,v.color,t,v.specular);
#endif
 if(Options.y!=0)c.rgb=saturate(c.rgb+v.specular.rgb);
 if(AlphaTest.x) {
  uint f=AlphaTest.y;float a=floor(saturate(c.a)*255+.5),ref=AlphaTest.z;
  bool accepted=f==8||(f==2&&a<ref)||(f==3&&a==ref)||(f==4&&a<=ref)||(f==5&&a>ref)||(f==6&&a!=ref)||(f==7&&a>=ref);
  clip(accepted?1:-1);
 }
#if FOG
 // D3D table fog uses device Z for affine projections, reciprocal RHW otherwise.
 bool affine=Projection[0][3]==0 && Projection[1][3]==0 && Projection[2][3]==0 && Projection[3][3]==1;
 float tableDepth=affine?v.position.z:rcp(v.position.w);
 float fog=Options.w!=0?FogFactor(Options.w,tableDepth):v.fog;
 c.rgb=lerp(FogColor.rgb,c.rgb,saturate(fog));
#endif
 return saturate(c);
}
