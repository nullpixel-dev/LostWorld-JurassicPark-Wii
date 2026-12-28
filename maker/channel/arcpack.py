# SPDX-License-Identifier: GPL-3.0-only
# arcpack.py OUT.arc FOLDER: the Homebrew Channel's packer without the modules it does not need here
import sys
class Any(object):
    def __getattr__(self,k): return self
    def __call__(self,*a,**k): return self
class Mod(type(sys)):
    def __getattr__(self,k):
        if k.startswith('__'): raise AttributeError(k)
        return Any()
class Find(object):
    def find_module(self,n,p=None): return self if n.split('.')[0]=='Crypto' or n.endswith('.Crypto') or '.Crypto.' in n else None
    def load_module(self,n):
        m=Mod(n); m.__path__=[]; sys.modules[n]=m; return m
sys.meta_path.append(Find())
import os; H=os.environ['HBC']; sys.path.insert(0,H+'/pywii/Common'); execfile(H+'/pywii/pywii-tools/arcpack.py')
