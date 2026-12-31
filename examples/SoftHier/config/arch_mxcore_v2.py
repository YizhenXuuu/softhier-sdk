class FlexClusterArch:

    def __init__(self):

        # Cluster
        self.num_cluster_x           = 4
        self.num_cluster_y           = 4
        self.num_core_per_cluster    = 1

        # TCDM
        self.cluster_tcdm_bank_width = 32
        self.cluster_tcdm_bank_nb    = 128

        self.cluster_tcdm_base       = 0x00000000
        self.cluster_tcdm_size       = 0x00100000
        self.cluster_tcdm_remote     = 0x30000000

        self.cluster_stack_base      = 0x10000000
        self.cluster_stack_size      = 0x00020000

        self.cluster_zomem_base      = 0x18000000
        self.cluster_zomem_size      = 0x00020000

        self.cluster_reg_base        = 0x20000000
        self.cluster_reg_size        = 0x00000200

        # Spatz
        self.spatz_attaced_core_list = [0]

        # MXCore
        self.mxcore_reg_base         = 0x00100000
        self.mxcore_reg_size         = 0x00000400
        self.mxcore_vs               = 32
        self.mxcore_npe              = 32
        self.mxcore_reuse            = 64
        self.mxcore_tcdm_bw          = 512

        # Interrupt controller
        self.itc_reg_base            = 0x00100400
        self.itc_reg_size            = 0x00000200

        # iDMA
        self.idma_outstand_txn       = 128
        self.idma_outstand_burst     = 256

        # NoC
        self.noc_outstanding         = 64
        self.noc_link_width          = 512

        # System
        self.instruction_mem_base    = 0x80000000
        self.instruction_mem_size    = 0x00010000

        self.soc_register_base       = 0x70000000
        self.soc_register_size       = 0x00010000
        self.soc_register_eoc        = 0x70000000

        # One west HBM2E channel per mesh row. Update the count when resizing.
        self.hbm_west_channels       = 4
        self.hbm_type                = "HBM2E-3600.json"
        self.hbm_start_base          = 0xc0000000
        # Channel bases are spaced 3 GiB apart. Only the first 2 GiB are mapped.
        self.hbm_node_addr_space     = 0xc0000000
        self.hbm_channel_size        = 0x80000000
        self.hbm_access_size         = 32

        # Legacy SDK definitions required by flex_runtime.h.
        # The legacy synchronization region is unmapped on V2.
        self.sync_base               = 0x40000000
        self.sync_interleave         = 0x00000080
        self.sync_special_mem        = 0x00000040
