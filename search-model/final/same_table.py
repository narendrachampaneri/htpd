import numpy as np
from model.search.get_models import finder_table
a,b=finder_table(),np.load('../nn/potion8_128.npy'); print(a.shape,b.shape,'largest difference',np.abs(a-b).max(), 'up to the sign', np.abs(np.abs(a)-np.abs(b)).max())
