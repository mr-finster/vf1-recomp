import re,numpy as np,sys
def load(p):
    s=open(p).read()
    V=np.array(re.findall(r'<vertex x="([^"]+)" y="([^"]+)" z="([^"]+)"',s),float)
    T=np.array(re.findall(r'<triangle v1="(\d+)" v2="(\d+)" v3="(\d+)"',s),int)
    return V,T
if __name__=='__main__':
    V,T=load(sys.argv[1]); print(len(V),len(T),V.min(0),V.max(0)); np.savez(sys.argv[2],V=V,T=T)
